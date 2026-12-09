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
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QVideoWidget>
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
    }

    QList<Song> songs() {
        QList<Song> out;
        QSqlQuery q("SELECT id,name,bpm,audio1,audio2,audio3,audio4,zone_count FROM songs ORDER BY position,id");
        if (!q.isActive()) {
            QSqlQuery alter;
            alter.exec("ALTER TABLE songs ADD COLUMN position INTEGER DEFAULT 0");
            q.exec("SELECT id,name,bpm,audio1,audio2,audio3,audio4,zone_count FROM songs ORDER BY id");
        }
        while (q.next()) {
            Song s;
            s.id=q.value(0).toInt(); s.name=q.value(1).toString(); s.bpm=q.value(2).toInt();
            int n=q.value(7).toInt();
            for(int i=0;i<n;i++) s.audioFiles << q.value(3+i).toString();
            out << s;
        }
        return out;
    }

    bool saveSong(const Song &s) {
        QSqlQuery q;
        if (s.id < 0) q.prepare("INSERT INTO songs(name,bpm,audio1,audio2,audio3,audio4,zone_count,position) VALUES(?,?,?,?,?,?,?,COALESCE((SELECT MAX(position)+1 FROM songs),0))");
        else q.prepare("UPDATE songs SET name=?,bpm=?,audio1=?,audio2=?,audio3=?,audio4=?,zone_count=? WHERE id=?");
        q.addBindValue(s.name); q.addBindValue(s.bpm);
        for(int i=0;i<4;i++) q.addBindValue(i<s.audioFiles.size()?s.audioFiles[i]:QString());
        q.addBindValue(s.audioFiles.size());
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
    SongDialog(QWidget *parent, const Song *existing=nullptr) : QDialog(parent) {
        setWindowTitle(existing ? "Editar música" : "Adicionar música");
        auto *layout=new QVBoxLayout(this);
        auto *form=new QFormLayout;
        name=new QLineEdit;
        bpm=new QSpinBox; bpm->setRange(1,400); bpm->setValue(120);
        zones=new QSpinBox; zones->setRange(1,4); zones->setValue(4);
        form->addRow("Nome:",name); form->addRow("BPM:",bpm); form->addRow("Divisões:",zones);
        layout->addLayout(form);
        for(int i=0;i<4;i++){
            auto *row=new QHBoxLayout;
            auto *label=new QLabel(QString("Áudio %1:").arg(i+1));
            auto *path=new QLineEdit; path->setReadOnly(true);
            auto *browse=new QPushButton("Escolher MP3");
            connect(browse,&QPushButton::clicked,this,[this,i,path]{
                QString f=QFileDialog::getOpenFileName(this,"Selecionar áudio",{}, "Áudio MP3 (*.mp3);;Todos os arquivos (*)");
                if(!f.isEmpty()){ paths[i]=f; path->setText(f); }
            });
            row->addWidget(label); row->addWidget(path,1); row->addWidget(browse);
            layout->addLayout(row); pathEdits[i]=path; browseButtons[i]=browse;
        }
        connect(zones,qOverload<int>(&QSpinBox::valueChanged),this,[this](int n){
            for(int i=0;i<4;i++){ pathEdits[i]->setEnabled(i<n); browseButtons[i]->setEnabled(i<n); }
        });
        auto *buttons=new QHBoxLayout;
        auto *save=new QPushButton("Salvar"); auto *cancel=new QPushButton("Cancelar");
        buttons->addStretch(); buttons->addWidget(save); buttons->addWidget(cancel); layout->addLayout(buttons);
        connect(save,&QPushButton::clicked,this,&QDialog::accept);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        if(existing){
            result=*existing; name->setText(existing->name); bpm->setValue(existing->bpm);
            zones->setValue(existing->audioFiles.size());
            for(int i=0;i<existing->audioFiles.size();i++){ paths[i]=existing->audioFiles[i]; pathEdits[i]->setText(paths[i]); }
        }
        zones->valueChanged(zones->value());
        resize(720,300);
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
    QLineEdit *pathEdits[4]{};
    QPushButton *browseButtons[4]{};
    QString paths[4];
};

class MainWindow : public QMainWindow {
public:
    MainWindow() : database(), player(new QMediaPlayer(this)), audioOutput(new QAudioOutput(this)) {
        setWindowTitle("Stage Control");
        resize(1000,700);
        player->setAudioOutput(audioOutput);
        audioOutput->setVolume(0.85);
        connect(player,&QMediaPlayer::mediaStatusChanged,this,[this](QMediaPlayer::MediaStatus st){
            if(st==QMediaPlayer::EndOfMedia) onAudioFinished();
        });
        buildHome();
        ensureRecordPath();
    }

private:
    Database database;
    QMediaPlayer *player;
    QAudioOutput *audioOutput;
    QWidget *central=nullptr;
    QListWidget *songList=nullptr;
    QLabel *cameraLabel=nullptr,*statusLabel=nullptr,*countdownLabel=nullptr;
    QTimer cameraTimer, countdownTimer;
    cv::VideoCapture camera;
    cv::Ptr<cv::FaceDetectorYN> faceDetector;
    cv::Mat lastFrame;
    QList<Song> playlist;
    int currentSong=0, currentZone=0, pendingZone=-1, countdownBeat=0;
    bool presenting=false, waitingForAudio=false;
    QString recordPath, sessionStart;
    QDateTime songStart;

    void setCentral(QWidget *w){ setCentralWidget(w); central=w; }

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
        if(!songList)return;
        songList->clear(); auto songs=database.songs();
        for(const auto &s:songs) songList->addItem(QString("%1 — %2 BPM — %3 divisões").arg(s.name).arg(s.bpm).arg(s.audioFiles.size()));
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
        auto songs=database.songs(); QList<int> ids;
        for(int i=0;i<songList->count();i++){
            QString name=songList->item(i)->text().section(" — ",0,0);
            for(const auto &s:songs) if(s.name==name && !ids.contains(s.id)){ids<<s.id;break;}
        }
        if(ids.size()==songs.size()) database.reorder(ids);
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
        QString model=QFileDialog::getOpenFileName(this,"Selecionar modelo facial YuNet",QDir::currentPath(),"Modelo ONNX (*.onnx)");
        if(model.isEmpty())return;
        try {
            faceDetector=cv::FaceDetectorYN::create(model.toStdString(),"",cv::Size(320,320),0.7f,0.3f,5000);
        } catch(const cv::Exception &e) {
            QMessageBox::critical(this,"Erro no detector",e.what()); return;
        }
        if(!camera.open(0)){QMessageBox::critical(this,"Câmera","Não foi possível abrir a câmera.");return;}
        camera.set(cv::CAP_PROP_FRAME_WIDTH,1280); camera.set(cv::CAP_PROP_FRAME_HEIGHT,720);
        presenting=true; currentSong=0; currentZone=0; pendingZone=-1; waitingForAudio=false;
        sessionStart=QDateTime::currentDateTime().toString("HH:mm:ss");
        buildPresentation();
        cameraTimer.start(33);
        connect(&cameraTimer,&QTimer::timeout,this,[this]{updateCamera();});
        startCountdown();
    }

    void buildPresentation(){
        auto *root=new QWidget; auto *v=new QVBoxLayout(root);
        statusLabel=new QLabel; statusLabel->setAlignment(Qt::AlignCenter);
        statusLabel->setStyleSheet("font-size:20px;font-weight:700");
        cameraLabel=new QLabel; cameraLabel->setMinimumSize(800,450); cameraLabel->setAlignment(Qt::AlignCenter);
        cameraLabel->setStyleSheet("background:#111;color:white");
        countdownLabel=new QLabel; countdownLabel->setAlignment(Qt::AlignCenter); countdownLabel->setStyleSheet("font-size:34px;font-weight:700");
        auto *stop=new QPushButton("Encerrar apresentação (Esc)");
        v->addWidget(statusLabel); v->addWidget(cameraLabel,1); v->addWidget(countdownLabel); v->addWidget(stop);
        setCentral(root);
        connect(stop,&QPushButton::clicked,this,[this]{finishPresentation();});
        auto *esc=new QShortcut(QKeySequence(Qt::Key_Escape),this);
        connect(esc,&QShortcut::activated,this,[this]{finishPresentation();});
        updateStatus();
    }

    void updateStatus(){
        if(currentSong>=playlist.size())return;
        statusLabel->setText(QString("Música %1/%2: %3 | Divisão %4/%5")
            .arg(currentSong+1).arg(playlist.size()).arg(playlist[currentSong].name)
            .arg(currentZone+1).arg(playlist[currentSong].audioFiles.size()));
    }

    void updateCamera(){
        if(!presenting || !camera.isOpened())return;
        camera >> lastFrame; if(lastFrame.empty())return;
        cv::Mat mirrored; cv::flip(lastFrame,mirrored,1);
        int width=mirrored.cols, height=mirrored.rows;
        int zoneWidth=width/4;
        cv::Rect input(0,0,width,height);
        faceDetector->setInputSize(mirrored.size());
        cv::Mat faces; faceDetector->detect(mirrored,faces);
        int detected=-1;
        if(!faces.empty()){
            float cx=faces.at<float>(0,0)+faces.at<float>(0,2)/2.0f;
            detected=std::clamp(int(cx/(width/4.0f)),0,3);
            // Zone count may be smaller than four; clamp to available zones.
            detected=std::min(detected,playlist[currentSong].audioFiles.size()-1);
            cv::rectangle(mirrored,cv::Rect(int(faces.at<float>(0,0)),int(faces.at<float>(0,1)),
                int(faces.at<float>(0,2)),int(faces.at<float>(0,3))),cv::Scalar(0,255,0),2);
            if(countdownTimer.isActive()==false && detected!=currentZone) requestZone(detected);
        }
        for(int i=1;i<4;i++) cv::line(mirrored,cv::Point(i*zoneWidth,0),cv::Point(i*zoneWidth,height),cv::Scalar(255,255,255),2);
        cv::putText(mirrored,"ESPELHO",cv::Point(20,35),cv::FONT_HERSHEY_SIMPLEX,0.8,cv::Scalar(255,255,255),2);
        cv::cvtColor(mirrored,mirrored,cv::COLOR_BGR2RGB);
        QImage image(mirrored.data,mirrored.cols,mirrored.rows,mirrored.step,QImage::Format_RGB888);
        cameraLabel->setPixmap(QPixmap::fromImage(image.copy()).scaled(cameraLabel->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));
    }

    void startCountdown(){
        countdownBeat=4; countdownLabel->setText("Preparar...");
        countdownTimer.setInterval(std::max(1,60000/playlist[currentSong].bpm));
        connect(&countdownTimer,&QTimer::timeout,this,[this]{
            if(countdownBeat>0){
                countdownLabel->setText(QString::number(countdownBeat));
                QApplication::beep(); --countdownBeat;
            }else{
                countdownTimer.stop(); countdownLabel->setText("TOCANDO");
                beginSongAudio();
            }
        });
        countdownTimer.start();
    }

    void beginSongAudio(){
        if(!presenting || currentSong>=playlist.size())return;
        songStart=QDateTime::currentDateTime();
        writeSongStart();
        currentZone=0; pendingZone=-1; playZone(currentZone);
    }

    void playZone(int zone){
        if(!presenting || currentSong>=playlist.size())return;
        currentZone=std::clamp(zone,0,playlist[currentSong].audioFiles.size()-1);
        waitingForAudio=false; updateStatus();
        player->stop();
        player->setSource(QUrl::fromLocalFile(playlist[currentSong].audioFiles[currentZone]));
        // A última divisão toca uma vez; ao terminar, a apresentação avança.
        player->setLoops(currentZone == playlist[currentSong].audioFiles.size()-1
                         ? 1 : QMediaPlayer::Infinite);
        player->play();
    }

    void requestZone(int zone){
        if(zone<0 || zone>=playlist[currentSong].audioFiles.size())return;
        if(zone==currentZone)return;
        pendingZone=zone;
        // The current loop is stopped only at its natural end; therefore use a
        // one-shot pass for the current segment when a transition is requested.
        if(!waitingForAudio){
            waitingForAudio=true;
            player->setLoops(1);
        }
    }

    void onAudioFinished(){
        if(!presenting)return;
        if(pendingZone>=0){
            int next=pendingZone; pendingZone=-1; playZone(next); return;
        }
        // Reaching the final horizontal zone means finish this song and advance.
        if(currentZone==playlist[currentSong].audioFiles.size()-1){
            player->stop(); writeSongEnd();
            ++currentSong;
            if(currentSong>=playlist.size()){finishPresentation();return;}
            countdownLabel->setText("Próxima música");
            startCountdown();
        } else {
            // Normal segment completion with no new face position: repeat it.
            playZone(currentZone);
        }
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
        if(!presenting)return;
        presenting=false; cameraTimer.stop(); countdownTimer.stop(); player->stop();
        if(camera.isOpened())camera.release();
        QString file=recordPath+"/Registro Apresentação "+QDate::currentDate().toString("yyyy-MM-dd")+".txt";
        QFile f(file);
        if(f.open(QIODevice::WriteOnly|QIODevice::Append|QIODevice::Text)){
            QTextStream out(&f);
            if(currentSong<playlist.size()) out << "Apresentação encerrada antes do fim.\n";
            out << "Fim da apresentação - " << QDateTime::currentDateTime().toString("HH:mm:ss") << "\n\n";
        }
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
