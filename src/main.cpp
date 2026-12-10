#include <QApplication>
#include <QMainWindow>
#include <QWidget>
#include <QDialog>
#include <QMessageBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QSpinBox>
#include <QListWidget>
#include <QLabel>
#include <QComboBox>
#include <QTimer>
#include <QDateTime>
#include <QTextStream>
#include <QSettings>
#include <QDebug>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QSlider>
#include <QGroupBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <algorithm>
#include <QUrl>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QImage>
#include <QPixmap>
#include <QKeySequence>
#include <QShortcut>
#include <QPointer>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QJsonDocument>
#include <QJsonArray>
#include <opencv2/opencv.hpp>
#include <opencv2/objdetect/face.hpp>
#include <array>
#include <memory>

struct Song {
    int id = -1;
    QString name;
    int bpm = 120;
    QStringList audioFiles; // one MP3 per horizontal zone, in order
};

enum class SwitchMode {
    WaitForEnd,   // marca a zona e só troca quando o áudio atual termina
    Instant       // para o áudio e toca o da zona onde a cabeça está
};

class Database {
public:
    Database() {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir);
        db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(dir + "/stage_control.sqlite");
        if (!db.open()) qFatal("Could not open SQLite database");
        QSqlQuery q;
        q.exec("CREATE TABLE IF NOT EXISTS songs (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, bpm INTEGER NOT NULL, audio1 TEXT, audio2 TEXT, audio3 TEXT, audio4 TEXT, zone_count INTEGER NOT NULL)");
        q.exec("CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY, value TEXT)");
        // Migração: colunas novas (position e audio_list) em bancos antigos
        const QSqlRecord cols = db.record("songs");
        if(cols.indexOf("position") < 0)   q.exec("ALTER TABLE songs ADD COLUMN position INTEGER DEFAULT 0");
        if(cols.indexOf("audio_list") < 0) q.exec("ALTER TABLE songs ADD COLUMN audio_list TEXT");
    }

    QList<Song> songs() {
        QList<Song> out;
        QSqlQuery q("SELECT id,name,bpm,audio1,audio2,audio3,audio4,zone_count,audio_list FROM songs ORDER BY position,id");
        while (q.next()) {
            Song s;
            s.id=q.value(0).toInt(); s.name=q.value(1).toString(); s.bpm=q.value(2).toInt();
            const QString json=q.value(8).toString();
            if(!json.isEmpty()){
                const QJsonArray arr=QJsonDocument::fromJson(json.toUtf8()).array();
                for(const auto &v:arr) s.audioFiles << v.toString();
            } else {
                // Músicas antigas (antes dos barramentos): até 4 áudios nas colunas audio1..audio4
                const int n=std::min(q.value(7).toInt(),4);
                for(int i=0;i<n;i++) s.audioFiles << q.value(3+i).toString();
            }
            out << s;
        }
        return out;
    }

    bool saveSong(const Song &s) {
        QSqlQuery q;
        if (s.id < 0) q.prepare("INSERT INTO songs(name,bpm,audio1,audio2,audio3,audio4,zone_count,audio_list,position) VALUES(?,?,?,?,?,?,?,?,COALESCE((SELECT MAX(position)+1 FROM songs),0))");
        else q.prepare("UPDATE songs SET name=?,bpm=?,audio1=?,audio2=?,audio3=?,audio4=?,zone_count=?,audio_list=? WHERE id=?");
        QJsonArray arr; for(const auto &f:s.audioFiles) arr.append(f);
        q.addBindValue(s.name); q.addBindValue(s.bpm);
        for(int i=0;i<4;i++) q.addBindValue(i<s.audioFiles.size()?s.audioFiles[i]:QString());
        q.addBindValue(static_cast<int>(s.audioFiles.size()));
        q.addBindValue(QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
        if(s.id>=0) q.addBindValue(s.id);
        return q.exec();
    }

    void removeSong(int id) { QSqlQuery q; q.prepare("DELETE FROM songs WHERE id=?"); q.addBindValue(id); q.exec(); }
    void reorder(const QList<int> &ids) {
        QSqlQuery q; q.prepare("UPDATE songs SET position=? WHERE id=?");
        for(int i=0;i<ids.size();++i){ q.bindValue(0,i); q.bindValue(1,ids[i]); q.exec(); }
    }
    QString setting(const QString &key) {
        QSqlQuery q; q.prepare("SELECT value FROM settings WHERE key=?"); q.addBindValue(key); q.exec();
        return q.next()?q.value(0).toString():QString();
    }
    void setSetting(const QString &key,const QString &value) {
        QSqlQuery q; q.prepare("INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)");
        q.addBindValue(key); q.addBindValue(value); q.exec();
    }
private:
    QSqlDatabase db;
};

class SongDialog : public QDialog {
public:
    static constexpr int kMaxAudios = 16;   // 4 barramentos de 4 áudios
    SongDialog(QWidget *parent, const Song *existing=nullptr) : QDialog(parent) {
        setWindowTitle(existing ? "Editar música" : "Adicionar música");
        auto *layout=new QVBoxLayout(this);
        auto *form=new QFormLayout;
        name=new QLineEdit;
        bpm=new QSpinBox; bpm->setRange(1,400); bpm->setValue(120);
        zones=new QSpinBox; zones->setRange(1,kMaxAudios); zones->setValue(4);
        form->addRow("Nome:",name); form->addRow("BPM:",bpm); form->addRow("Total de áudios:",zones);
        layout->addLayout(form);
        auto *hint=new QLabel("Cada grupo de 4 áudios é um barramento (1-4, 5-8, 9-12, 13-16). "
                              "Na apresentação, a tecla ESPAÇO passa para o próximo barramento.");
        hint->setWordWrap(true); layout->addWidget(hint);
        auto *scroll=new QScrollArea; scroll->setWidgetResizable(true);
        auto *inner=new QWidget; auto *rows=new QVBoxLayout(inner);
        for(int i=0;i<kMaxAudios;i++){
            auto *row=new QHBoxLayout;
            auto *label=new QLabel(QString("Áudio %1 (barramento %2):").arg(i+1).arg(i/4+1));
            label->setMinimumWidth(170);
            auto *path=new QLineEdit; path->setReadOnly(true);
            auto *browse=new QPushButton("Escolher MP3");
            connect(browse,&QPushButton::clicked,this,[this,i,path]{
                QString f=QFileDialog::getOpenFileName(this,"Selecionar áudio",{}, "Áudio MP3 (*.mp3);;Todos os arquivos (*)");
                if(!f.isEmpty()){ paths[i]=f; path->setText(f); }
            });
            row->addWidget(label); row->addWidget(path,1); row->addWidget(browse);
            rows->addLayout(row); pathEdits[i]=path; browseButtons[i]=browse;
        }
        rows->addStretch();
        scroll->setWidget(inner); layout->addWidget(scroll,1);
        connect(zones,qOverload<int>(&QSpinBox::valueChanged),this,[this](int n){
            for(int i=0;i<kMaxAudios;i++){ pathEdits[i]->setEnabled(i<n); browseButtons[i]->setEnabled(i<n); }
        });
        auto *buttons=new QHBoxLayout;
        auto *save=new QPushButton("Salvar"); auto *cancel=new QPushButton("Cancelar");
        buttons->addStretch(); buttons->addWidget(save); buttons->addWidget(cancel); layout->addLayout(buttons);
        connect(save,&QPushButton::clicked,this,&QDialog::accept);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        if(existing){
            result=*existing; name->setText(existing->name); bpm->setValue(existing->bpm);
            zones->setValue(static_cast<int>(existing->audioFiles.size()));
            for(int i=0;i<existing->audioFiles.size() && i<kMaxAudios;i++){ paths[i]=existing->audioFiles[i]; pathEdits[i]->setText(paths[i]); }
        }
        zones->valueChanged(zones->value());
        resize(820,560);
    }
    Song song() const {
        Song s=result; s.name=name->text().trimmed(); s.bpm=bpm->value(); s.audioFiles.clear();
        for(int i=0;i<zones->value();i++) s.audioFiles << paths[i];
        return s;
    }
private:
    Song result;
    QLineEdit *name=nullptr;
    QSpinBox *bpm=nullptr,*zones=nullptr;
    QLineEdit *pathEdits[kMaxAudios]{};
    QPushButton *browseButtons[kMaxAudios]{};
    QString paths[kMaxAudios];
};

class MainWindow : public QMainWindow {
public:
    MainWindow() : database() {
        setWindowTitle("Stage Control");
        resize(1000,700);
        // NÃO criar player aqui — ele nasce em ensurePlayer(), sob demanda.

        buildHome();
        ensureRecordPath();
        switchMode = (database.setting("switch_mode") == "instant") ? SwitchMode::Instant : SwitchMode::WaitForEnd;
        auto *escKey = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        connect(escKey, &QShortcut::activated, this, [this]{ if(presenting) finishPresentation(); });
        auto *modeKey = new QShortcut(QKeySequence(Qt::Key_M), this);
        connect(modeKey, &QShortcut::activated, this, [this]{ if(presenting) toggleSwitchMode(); });
        auto *spaceKey = new QShortcut(QKeySequence(Qt::Key_Space), this);
        connect(spaceKey, &QShortcut::activated, this, [this]{ if(presenting) skipToNextBank(); });

        // Conectar timers UMA VEZ aqui (não a cada apresentação)
        connect(&cameraTimer, &QTimer::timeout, this, [this]{ updateCamera(); });
        connect(&countdownTimer, &QTimer::timeout, this, [this]{
            if(countdownBeat > 0){
                countdownLabel->setText(QString::number(countdownBeat));
                QApplication::beep(); --countdownBeat;
            } else {
                countdownTimer.stop(); countdownLabel->setText("TOCANDO");
                beginSongAudio();
            }
        });
    }
private:
    Database database;
    QMediaPlayer *player = nullptr;
    QAudioOutput *audioOutput = nullptr;
    QWidget *central=nullptr;
    QListWidget *songList=nullptr;
    QLabel *cameraLabel=nullptr,*statusLabel=nullptr,*countdownLabel=nullptr;
    QTimer cameraTimer, countdownTimer;
    cv::VideoCapture camera;
    cv::CascadeClassifier faceCascade;
    cv::Mat lastFrame;
    QList<Song> playlist;
    int currentSong=0, currentZone=0, pendingZone=-1, countdownBeat=0;
    int currentBank=0;   // barramento atual: 0 = áudios 1-4, 1 = áudios 5-8, ...
    int lastDetectedZone=0;
    int dwellCandidate = -1;
    qint64 dwellStart = 0;
    int dwellMs = 200;
    SwitchMode switchMode = SwitchMode::WaitForEnd;
    QPointer<QComboBox> modeCombo;
    bool presenting=false, waitingForAudio=false;
    QString recordPath, sessionStart;
    QDateTime songStart;

    void setCentral(QWidget *w){ setCentralWidget(w); central=w; }
	    void ensurePlayer(){
        if(player) return;
        player = new QMediaPlayer(this);
        audioOutput = new QAudioOutput(this);
        audioOutput->setVolume(0.85);
        player->setAudioOutput(audioOutput);
        connect(player,&QMediaPlayer::mediaStatusChanged,this,[this](QMediaPlayer::MediaStatus st){
            if(st==QMediaPlayer::EndOfMedia) onAudioFinished();
        });
    }   // ← chave de fechamento que estava faltando

    void buildHome(){
        auto *root=new QWidget; auto *v=new QVBoxLayout(root);
        auto *title=new QLabel("STAGE CONTROL"); title->setAlignment(Qt::AlignCenter);
        title->setStyleSheet("font-size:30px;font-weight:700;padding:24px;");
        auto *start=new QPushButton("COMEÇAR APRESENTAÇÃO"); start->setMinimumHeight(90);
        start->setStyleSheet("font-size:22px;font-weight:700;background:#276749;color:white;border-radius:12px;");
        auto *program=new QPushButton("Programar apresentação"); auto *records=new QPushButton("Registro da apresentação"); auto *quit=new QPushButton("Sair do aplicativo");
        for(auto *b:{program,records,quit}) b->setMinimumHeight(52);
        v->addWidget(title); v->addWidget(start); v->addWidget(program); v->addWidget(records); v->addWidget(quit); v->addStretch();
        setCentral(root);
        connect(start,&QPushButton::clicked,this,[this]{startPresentation();});
        connect(program,&QPushButton::clicked,this,[this]{buildProgram();});
        connect(records,&QPushButton::clicked,this,[this]{openRecords();});
        connect(quit,&QPushButton::clicked,qApp,&QApplication::quit);
    }

    void buildProgram(){
        auto *root=new QWidget; auto *v=new QVBoxLayout(root);
        auto *title=new QLabel("Programar apresentação"); title->setStyleSheet("font-size:24px;font-weight:700");
        songList=new QListWidget; songList->setDragDropMode(QAbstractItemView::InternalMove);
        refreshSongList();
        auto *buttons=new QHBoxLayout;
        auto *add=new QPushButton("Adicionar música"); auto *edit=new QPushButton("Editar"); auto *remove=new QPushButton("Excluir");
        auto *up=new QPushButton("Subir"); auto *down=new QPushButton("Descer"); auto *back=new QPushButton("Voltar");
        for(auto *b:{add,edit,remove,up,down,back}) buttons->addWidget(b);
        v->addWidget(title); v->addWidget(songList); v->addLayout(buttons); setCentral(root);
        connect(add,&QPushButton::clicked,this,[this]{editSong(-1);});
        connect(edit,&QPushButton::clicked,this,[this]{editSong(songList->currentRow());});
        connect(remove,&QPushButton::clicked,this,[this]{
            int r=songList->currentRow(); if(r<0)return;
            auto s=database.songs(); if(r<s.size()) database.removeSong(s[r].id); refreshSongList();
        });
        connect(up,&QPushButton::clicked,this,[this]{moveSong(-1);});
        connect(down,&QPushButton::clicked,this,[this]{moveSong(1);});
        connect(back,&QPushButton::clicked,this,[this]{buildHome();});
        connect(songList->model(),&QAbstractItemModel::rowsMoved,this,[this]{saveVisualOrder();});
    }

    void refreshSongList(){
    if(!songList) return;
    songList->clear();
    auto songs = database.songs();
    for(const auto &s : songs){
        auto *item = new QListWidgetItem(
            QString("%1 — %2 BPM — %3 áudios (%4 barramento%5)")
                .arg(s.name).arg(s.bpm).arg(s.audioFiles.size())
                .arg((s.audioFiles.size()+3)/4).arg(QString((s.audioFiles.size()+3)/4 > 1 ? "s" : "")));
        item->setData(Qt::UserRole, s.id);   // ← guarda o id real
        songList->addItem(item);
    }
}

    void editSong(int row){
        auto songs=database.songs(); Song old; const Song *ptr=nullptr;
        if(row>=0 && row<songs.size()){old=songs[row];ptr=&old;}
        SongDialog dialog(this,ptr);
        if(dialog.exec()!=QDialog::Accepted)return;
        Song s=dialog.song();
        if(s.name.isEmpty() || s.audioFiles.isEmpty()){QMessageBox::warning(this,"Dados incompletos","Informe o nome e selecione os áudios de todas as divisões.");return;}
        for(const auto &f:s.audioFiles) if(!QFile::exists(f)){QMessageBox::warning(this,"Arquivo inválido","Um dos arquivos selecionados não existe.");return;}
        database.saveSong(s); refreshSongList();
    }

    void moveSong(int delta){
        int row=songList->currentRow(), target=row+delta;
        if(row<0 || target<0 || target>=songList->count())return;
        auto *item=songList->takeItem(row); songList->insertItem(target,item); songList->setCurrentRow(target); saveVisualOrder();
    }

    void saveVisualOrder(){
    QList<int> ids;
    for(int i = 0; i < songList->count(); ++i)
        ids << songList->item(i)->data(Qt::UserRole).toInt();
    if(ids.size() > 0) database.reorder(ids);
}

    void ensureRecordPath(){
        recordPath=database.setting("record_path");
        if(recordPath.isEmpty() || !QDir().exists(recordPath)){
            QString dir=QFileDialog::getExistingDirectory(this,"Escolha a pasta para salvar os registros");
            if(dir.isEmpty()) dir=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
            recordPath=dir; database.setSetting("record_path",recordPath);
        }
    }

    void startPresentation(){
        playlist=database.songs();
        if(playlist.isEmpty()){QMessageBox::information(this,"Sem músicas","Adicione músicas antes de começar.");return;}
        for(const auto &s:playlist){
            if(s.audioFiles.isEmpty()){QMessageBox::warning(this,"Áudio ausente","Uma música não possui áudio.");return;}
            for(const auto &f:s.audioFiles) if(!QFile::exists(f)){QMessageBox::warning(this,"Arquivo ausente","Não foi encontrado: "+f);return;}
        }
                // Haar Cascade: vem com o OpenCV, não precisa de arquivo externo
        QString cascadePath = "/usr/share/opencv4/haarcascades/haarcascade_frontalface_default.xml";
        if(!QFile::exists(cascadePath)){
            QMessageBox::critical(this, "Detector",
                "Haar Cascade não encontrado em:\n" + cascadePath);
            return;
        }
        if(!faceCascade.load(cascadePath.toStdString())){
            QMessageBox::critical(this, "Detector",
                "Falha ao carregar Haar Cascade:\n" + cascadePath);
            return;
        }
        qDebug() << "[CAM] Haar Cascade carregado:" << cascadePath;
        if(!camera.open(0, cv::CAP_V4L2)){
    QMessageBox::critical(this,"Câmera","Não foi possível abrir a câmera (V4L2).");
    return;
}
qDebug() << "[CAM] open(V4L2) isOpened:" << camera.isOpened();
// NÃO chame camera.set(1280,720) aqui.
        presenting=true; currentSong=0; currentBank=0; currentZone=0; pendingZone=-1; waitingForAudio=false;
        lastDetectedZone=0;
        dwellCandidate=-1; dwellStart=0;
        sessionStart=QDateTime::currentDateTime().toString("HH:mm:ss");
        buildPresentation();
        showFullScreen();
        cameraTimer.start(33);
        startCountdown();
    }

    void buildPresentation(){
        auto *root=new QWidget; auto *v=new QVBoxLayout(root);
        statusLabel=new QLabel; statusLabel->setAlignment(Qt::AlignCenter);
        statusLabel->setStyleSheet("font-size:20px;font-weight:700");
        cameraLabel=new QLabel; cameraLabel->setMinimumSize(800,450); cameraLabel->setAlignment(Qt::AlignCenter);
        cameraLabel->setStyleSheet("background:#111;color:white");
        countdownLabel=new QLabel; countdownLabel->setAlignment(Qt::AlignCenter); countdownLabel->setStyleSheet("font-size:34px;font-weight:700");
        auto *stop=new QPushButton("Encerrar apresentação (Esc)"); stop->setFocusPolicy(Qt::NoFocus);
        auto *modeRow=new QHBoxLayout;
        auto *modeText=new QLabel("Modo de troca (tecla M):");
        auto *combo=new QComboBox; combo->setFocusPolicy(Qt::NoFocus);
        combo->addItem("Esperar o áudio terminar");
        combo->addItem("Troca instantânea (onde a cabeça estiver)");
        combo->setCurrentIndex(switchMode==SwitchMode::Instant ? 1 : 0);
        modeCombo=combo;
        modeRow->addStretch(); modeRow->addWidget(modeText); modeRow->addWidget(combo); modeRow->addStretch();
        v->addWidget(statusLabel); v->addLayout(modeRow); v->addWidget(cameraLabel,1); v->addWidget(countdownLabel); v->addWidget(stop);
        setCentral(root);
        connect(stop,&QPushButton::clicked,this,[this]{finishPresentation();});
        connect(combo,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int i){
            setSwitchMode(i==1 ? SwitchMode::Instant : SwitchMode::WaitForEnd);
        });
        updateStatus();
    }

    static constexpr int kZonesPerBank = 4;
    int audioCount() const {
        return currentSong<playlist.size() ? static_cast<int>(playlist[currentSong].audioFiles.size()) : 0;
    }
    int bankCount() const { return std::max(1,(audioCount()+kZonesPerBank-1)/kZonesPerBank); }
    int zonesInBank(int bank) const { return std::clamp(audioCount()-bank*kZonesPerBank, 1, kZonesPerBank); }
    QString audioPath(int bank,int zone) const {
        const int idx=bank*kZonesPerBank+zone;
        return (currentSong<playlist.size() && idx<playlist[currentSong].audioFiles.size())
            ? playlist[currentSong].audioFiles[idx] : QString();
    }

    void updateStatus(){
        if(!statusLabel || currentSong>=playlist.size())return;
        const QString modeText = (switchMode==SwitchMode::Instant)
            ? "Troca instantânea" : "Esperar o fim do áudio";
        const int first=currentBank*kZonesPerBank+1;
        const int last=first+zonesInBank(currentBank)-1;
        QString text = QString("Música %1/%2: %3 | Barramento %4/%5 (áudios %6-%7) | Divisão %8/%9 | %10")
            .arg(currentSong+1).arg(playlist.size()).arg(playlist[currentSong].name)
            .arg(currentBank+1).arg(bankCount()).arg(first).arg(last)
            .arg(currentZone+1).arg(zonesInBank(currentBank)).arg(modeText);
        if(pendingZone>=0) text += QString(" → próxima: divisão %1").arg(pendingZone+1);
        statusLabel->setText(text);
    }

    void setSwitchMode(SwitchMode mode){
        if(switchMode==mode) return;
        switchMode=mode;
        pendingZone=-1; dwellCandidate=-1;
        database.setSetting("switch_mode", mode==SwitchMode::Instant ? "instant" : "wait");
        if(modeCombo){
            QSignalBlocker blocker(modeCombo.data());
            modeCombo->setCurrentIndex(mode==SwitchMode::Instant ? 1 : 0);
        }
        updateStatus();
    }

    void toggleSwitchMode(){
        setSwitchMode(switchMode==SwitchMode::Instant ? SwitchMode::WaitForEnd : SwitchMode::Instant);
    }

    // Chamada a cada frame com a zona (já limitada ao nº de áudios) onde a cabeça está.
    void handleDetectedZone(int detected){
        if(countdownTimer.isActive()) return;   // durante a contagem inicial não troca nada

        if(detected == currentZone){
            // Cabeça voltou para a zona que já toca: cancela qualquer troca marcada
            dwellCandidate = -1;
            if(pendingZone != -1){ pendingZone = -1; updateStatus(); }
            return;
        }
        if(detected != dwellCandidate){
            // Entrou numa zona diferente: começa a medir a permanência
            dwellCandidate = detected;
            dwellStart = QDateTime::currentMSecsSinceEpoch();
            return;
        }
        if(QDateTime::currentMSecsSinceEpoch() - dwellStart < dwellMs) return;

        // Permanência confirmada
        dwellCandidate = -1;
        if(switchMode == SwitchMode::Instant){
            pendingZone = -1;
            playZone(detected);                 // para e toca onde a cabeça está
        } else if(pendingZone != detected){
            pendingZone = detected;             // espera o áudio atual terminar
            updateStatus();                     // a troca acontece em onAudioFinished()
        }
    }
    
            void updateCamera(){
        if(!presenting) return;
        if(!camera.isOpened()){ qDebug() << "[CAM] isOpened()==false"; return; }

        camera >> lastFrame;
        if(lastFrame.empty()) return;

        cv::Mat mirrored; cv::flip(lastFrame, mirrored, 1);
        const int width  = mirrored.cols;
        const int height = mirrored.rows;
        const int zoneWidth = width / 4;
        const int zoneCount = zonesInBank(currentBank);

        // ---------- DESENHO DAS ZONAS ----------
        for(int i = 0; i < 4; ++i){
            int x0 = i * zoneWidth;
            int x1 = (i == 3) ? width : (i + 1) * zoneWidth;
            bool active = (i == currentZone);
            bool valid  = (i < zoneCount);

            if(active && valid){
                cv::Mat overlay = mirrored.clone();
                cv::rectangle(overlay, cv::Rect(x0, 0, x1 - x0, height),
                              cv::Scalar(0, 200, 0), cv::FILLED);
                cv::addWeighted(overlay, 0.22, mirrored, 0.78, 0, mirrored);
            }

            if(i > 0){
                cv::line(mirrored, cv::Point(x0, 0), cv::Point(x0, height),
                         cv::Scalar(255, 255, 255), 3);
            }

            // ---------- NÚMERO com caixa escura ----------
            std::string num = std::to_string(currentBank * kZonesPerBank + i + 1);   // 1-4, 5-8, ...
            int fontFace = cv::FONT_HERSHEY_DUPLEX;
            double fontScale = std::max(1.0, zoneWidth / 140.0);
            int thick = std::max(3, (int)(zoneWidth / 50));

            int baseline = 0;
            cv::Size sz = cv::getTextSize(num, fontFace, fontScale, thick, &baseline);

            int numX = x0 + (zoneWidth - sz.width) / 2;
            int numY = sz.height + 20;   // 20px do topo da imagem

            int pad = 10;
            int bx0 = std::max(0, numX - pad);
            int by0 = std::max(0, numY - sz.height - pad);
            int bx1 = std::min(width,  numX + sz.width + pad);
            int by1 = std::min(height, numY + pad);
            cv::Rect bgRect(bx0, by0, bx1 - bx0, by1 - by0);

            if(bgRect.width > 0 && bgRect.height > 0){
                cv::Mat roi = mirrored(bgRect);
                cv::Mat dark(roi.size(), roi.type(), cv::Scalar(0, 0, 0));
                cv::addWeighted(dark, 0.65, roi, 0.35, 0, roi);
            }

            cv::Scalar cor = !valid   ? cv::Scalar(160,160,160)
                           : active  ? cv::Scalar(0,255,0)
                                     : cv::Scalar(255,255,255);
            cv::putText(mirrored, num, cv::Point(numX, numY),
                        fontFace, fontScale, cor, thick);

            // ---------- NOME DO MP3 ----------
            if(valid){
                QString fname = QFileInfo(audioPath(currentBank, i)).fileName();
                if(fname.length() > 22) fname = fname.left(19) + "...";
                std::string fn = fname.toStdString();

                int nameFace = cv::FONT_HERSHEY_SIMPLEX;
                double nameScale = std::max(0.5, zoneWidth / 250.0);
                int nameThick = std::max(1, (int)(zoneWidth / 90));

                int base2 = 0;
                cv::Size s2 = cv::getTextSize(fn, nameFace, nameScale, nameThick, &base2);
                cv::Point org2(x0 + (zoneWidth - s2.width)/2, height - 20);

                cv::putText(mirrored, fn, org2 + cv::Point(1,1),
                            nameFace, nameScale, cv::Scalar(0,0,0), nameThick+2);
                cv::putText(mirrored, fn, org2,
                            nameFace, nameScale,
                            active ? cv::Scalar(0,255,0) : cv::Scalar(230,230,230), nameThick);
            }
        }

        // Barra verde no topo
        if(zoneCount > 0){
            int bx0 = currentZone * zoneWidth;
            int bx1 = (currentZone == 3) ? width : (currentZone + 1) * zoneWidth;
            cv::rectangle(mirrored, cv::Rect(bx0, 0, bx1 - bx0, 8),
                          cv::Scalar(0, 255, 0), cv::FILLED);
        }
        
                // Zona pendente (aguardando o áudio atual terminar) — em amarelo
        if(pendingZone >= 0 && pendingZone < zoneCount){
            int px0 = pendingZone * zoneWidth;
            int px1 = (pendingZone == 3) ? width : (pendingZone + 1) * zoneWidth;
            cv::rectangle(mirrored, cv::Rect(px0, 0, px1 - px0, height),
                          cv::Scalar(0, 220, 255), 4);
            cv::putText(mirrored, "aguardando...",
                        cv::Point(px0 + 12, height / 2),
                        cv::FONT_HERSHEY_SIMPLEX, 0.8,
                        cv::Scalar(0, 220, 255), 2);
        }

        cv::putText(mirrored, "ESPELHO", cv::Point(20, height - 5),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(255,255,255), 2);
        cv::putText(mirrored, switchMode == SwitchMode::Instant ? "MODO: INSTANTANEO" : "MODO: ESPERAR FIM",
                    cv::Point(std::max(20, width - 300), height - 5),
                    cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(255,255,255), 2);

                                // ---------- DETECÇÃO FACIAL (Haar Cascade) ----------
        if(!faceCascade.empty()){
            cv::Mat gray;
            cv::cvtColor(mirrored, gray, cv::COLOR_BGR2GRAY);
            cv::equalizeHist(gray, gray);

            std::vector<cv::Rect> faces;
            faceCascade.detectMultiScale(gray, faces, 1.1, 3, 0, cv::Size(50, 50));

            if(!faces.empty()){
                // Pega o MAIOR rosto (o mais próximo da câmera)
                cv::Rect best = faces[0];
                for(const auto &f : faces) if(f.area() > best.area()) best = f;

                int cx = best.x + best.width / 2;
                int detected = std::clamp(cx / zoneWidth, 0, 3);
                detected = std::min(detected, zoneCount - 1);

                lastDetectedZone = detected;

                // Quadrado (zona) onde a cabeça está agora: CIANO
                // (verde = tocando, amarelo = próxima/pendente)
                {
                    const int hx0 = detected * zoneWidth;
                    const int hx1 = (detected == 3) ? width : (detected + 1) * zoneWidth;
                    cv::rectangle(mirrored, cv::Rect(hx0 + 3, 3, hx1 - hx0 - 6, height - 6),
                                  cv::Scalar(255, 200, 0), 3);
                    cv::circle(mirrored, cv::Point(cx, best.y + best.height / 2), 7,
                               cv::Scalar(255, 200, 0), cv::FILLED);
                }

                cv::rectangle(mirrored, best, cv::Scalar(0,255,0), 2);

                handleDetectedZone(detected);
            }
        }

        // ---------- PARA O QT — KeepAspectRatio (FIT, sem crop) ----------
        cv::cvtColor(mirrored, mirrored, cv::COLOR_BGR2RGB);
        QImage image(mirrored.data, mirrored.cols, mirrored.rows,
                     static_cast<int>(mirrored.step), QImage::Format_RGB888);

        QPixmap pix = QPixmap::fromImage(image.copy());
        QSize target = cameraLabel->size();
        if(target.width() <= 0 || target.height() <= 0) return;


        cameraLabel->setPixmap(pix.scaled(target, Qt::KeepAspectRatio,
                                          Qt::SmoothTransformation));
    }

	void startCountdown(){
    	countdownBeat=4; countdownLabel->setText("Preparar...");
    	countdownTimer.setInterval(std::max(1,60000/playlist[currentSong].bpm));
    	countdownTimer.start();
	}

           void beginSongAudio(){
        if(!presenting || currentSong>=playlist.size())return;
        songStart=QDateTime::currentDateTime();
        writeSongStart();
        // Começa na zona onde o rosto foi detectado por último,
        // limitado ao número de divisões da música atual.
        currentBank = 0;
        currentZone = std::min(lastDetectedZone, zonesInBank(0) - 1);
        pendingZone = -1;
        playZone(currentZone);
    }

        void playZone(int zone){
        if(!presenting || currentSong>=playlist.size())return;
        ensurePlayer();
        currentZone = std::clamp(zone, 0, zonesInBank(currentBank) - 1);
        waitingForAudio = false;
        updateStatus();
        player->stop();
        player->setSource(QUrl::fromLocalFile(audioPath(currentBank, currentZone)));
        player->setLoops(1);   // toca uma vez; o "loop" é feito em onAudioFinished
        player->play();
        qDebug() << "[PLAY] zona" << currentZone
                 << "barramento" << currentBank + 1 << "arquivo" << audioPath(currentBank, currentZone);
    }

                void requestZone(int zone){
        Q_UNUSED(zone);   // substituído pelo mecanismo de dwell; não usado
    }

    void onAudioFinished(){
        if(!presenting)return;
        if(pendingZone>=0){
            int next=pendingZone; pendingZone=-1; playZone(next); return;
        }
        // Terminou o áudio da última divisão do barramento: vai para o próximo barramento
        // (ou para a próxima música, se este era o último barramento).
        if(currentZone==zonesInBank(currentBank)-1){
            advanceBank();
        } else {
            // Normal segment completion with no new face position: repeat it.
            playZone(currentZone);
        }
    }

    // O barramento acabou (último áudio terminou) ou o usuário apertou ESPAÇO.
    void advanceBank(){
        if(!presenting || currentSong>=playlist.size()) return;
        if(currentBank+1 < bankCount()){
            ++currentBank;
            pendingZone=-1; dwellCandidate=-1;
            currentZone = std::min(lastDetectedZone, zonesInBank(currentBank)-1);
            writeBankStart();
            playZone(currentZone);   // toca já na divisão onde a cabeça está
            return;
        }
        advanceSong();               // era o último barramento
    }

    void advanceSong(){
        if(player) player->stop();
        writeSongEnd();
        ++currentSong;
        currentBank=0; currentZone=0; pendingZone=-1; dwellCandidate=-1;
        if(currentSong>=playlist.size()){ finishPresentation(); return; }
        updateStatus();
        countdownLabel->setText("Próxima música");
        startCountdown();
    }

    // Tecla ESPAÇO: passa para o próximo barramento sem esperar o áudio acabar.
    void skipToNextBank(){
        if(!presenting || countdownTimer.isActive()) return;   // ignora durante a contagem inicial
        advanceBank();
    }

    void writeBankStart(){
        if(recordPath.isEmpty() || currentSong>=playlist.size())return;
        QFile f(recordFilePath());
        if(!f.open(QIODevice::WriteOnly|QIODevice::Append|QIODevice::Text))return;
        QTextStream out(&f);
        out << "  Barramento " << (currentBank+1) << " (áudios " << (currentBank*kZonesPerBank+1) << "-"
            << (currentBank*kZonesPerBank+zonesInBank(currentBank)) << "): "
            << QDateTime::currentDateTime().toString("HH:mm:ss") << "\n";
    }

    QString recordFilePath() const {
        return recordPath + "/Registro Apresentação " +
               QDate::currentDate().toString("yyyy-MM-dd") + ".txt";
    }

    void writeSongStart(){
        if(recordPath.isEmpty() || currentSong>=playlist.size())return;
        QFile f(recordFilePath());
        if(!f.open(QIODevice::WriteOnly|QIODevice::Append|QIODevice::Text))return;
        QTextStream out(&f);
        out << "Início \"" << playlist[currentSong].name << "\": "
            << songStart.toString("HH:mm:ss") << "\n";
    }

    void writeSongEnd(){
        if(recordPath.isEmpty() || currentSong>=playlist.size())return;
        QFile f(recordFilePath());
        if(!f.open(QIODevice::WriteOnly|QIODevice::Append|QIODevice::Text))return;
        QTextStream out(&f);
        out << "Fim \"" << playlist[currentSong].name << "\": "
            << QDateTime::currentDateTime().toString("HH:mm:ss") << "\n\n";
    }

    void finishPresentation(){
    if(!presenting) return;
    presenting = false;
    cameraTimer.stop();
    countdownTimer.stop();
    if(player) player->stop();
    if(camera.isOpened()) camera.release();

    QString file = recordPath + "/Registro Apresentação " +
                   QDate::currentDate().toString("yyyy-MM-dd") + ".txt";
    QFile f(file);
    if(f.open(QIODevice::WriteOnly|QIODevice::Append|QIODevice::Text)){
        QTextStream out(&f);
        if(currentSong < playlist.size())
            out << "Apresentação encerrada antes do fim.\n";
        out << "Fim da apresentação - "
            << QDateTime::currentDateTime().toString("HH:mm:ss") << "\n\n";
    }
    showNormal();          // ← sai do fullscreen
    buildHome();
}

    void openRecords(){
        ensureRecordPath();
        QString f=QFileDialog::getOpenFileName(this,"Abrir registro",recordPath,"Arquivos de texto (*.txt)");
        if(!f.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(f));
    }
};
int main(int argc,char *argv[]){
    QApplication app(argc,argv);
    MainWindow window; window.show();
    return app.exec();
}
