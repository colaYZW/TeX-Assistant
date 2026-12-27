#pragma once

class EditorBridgeAction : public QAction {
    Q_OBJECT
    Q_PROPERTY(QObject *buildManager READ buildManager WRITE setBuildManager)
    Q_PROPERTY(QObject *documents READ documents WRITE setDocuments)
public:
    using QAction::QAction;
    QObject *buildManager() const { return manager.data(); }
    QObject *documents() const { return documentManager.data(); }
    void setBuildManager(QObject *value) { manager=value && value->inherits("BuildManager")?value:nullptr; }
    void setDocuments(QObject *value) { documentManager=value && value->inherits("LatexDocuments")?value:nullptr; }
    // An explicit TeX root never needs recursive document traversal.
    Q_INVOKABLE QString explicitRoot(const QString &file,const QString &hint);
    QString rootForFile(const QString &file) const;
private:
    QPointer<QObject> manager,documentManager;
    QString lastSource,lastHint;
};

class SidebarBuild : public QObject {
    Q_OBJECT
public:
    SidebarBuild(QMainWindow *window,EditorBridgeAction *bridge,QObject *parent);
    bool contains(const QString &receipt) const;
    bool changingContext() const;
    bool isOpen(const QString &path)const{return document(path)!=nullptr;}
    QString currentRoot() const;
    void enqueue(const QString &receipt,const QString &file,const QJsonObject &build);
    // A restored pending receipt can be saved before the first fresh capture.
    std::function<bool()> prepareBridge;
    // The controller owns receipt storage and knows how to recognize a
    // retained change after an independent edit to the same file.
    std::function<bool(const QString &,const QString &)> retainsEdit;

signals:
    void updated(const QStringList &receipts,const QJsonObject &build);

private slots:
    void watchProcess();
    void buildEnded();

private:
    struct Output {
        QString file;
        QDateTime before;
        qint64 size=-1;
        explicit Output(const QString &path):file(path){
            QFileInfo info(path);
            if(info.isFile()){before=info.lastModified();size=info.size();}
        }
        bool changed() const {
            const QFileInfo info(file);
            return info.isFile() && (info.lastModified()!=before || info.size()!=size);
        }
    };
    struct Target {
        QString source;
        QStringList inputs;
        bool retry=false;
        int retries=0;
    };
    struct Job {
        QString root,source,logHint;
        QStringList receipts;
        QHash<QString,Target> targets;
        int line=0;
    };
    struct BuildSnapshot {
        QString id,inputHash;
        QMap<QString,QByteArray> hashes;
        bool valid=true;
    };
    struct EditorContext {
        QPointer<QObject> previous,target;
        QPointer<QWidget> focus;
        bool entered=false;
    };
    QMainWindow *window;
    EditorBridgeAction *bridge;
    QPointer<QObject> manager;
    QList<Job> pending;
    Job active;
    BuildSnapshot snapshot;
    QList<QMetaObject::Connection> processConnections;
    QSet<QProcess*> observed;
    QList<Output> logs,pdfs;
    QDateTime startedAt;
    QString firstExitError;
    int started=0,finished=0;
    bool scheduled=false,ending=false,switchingContext=false,launching=false;


    void schedule(int delay=0);
    QObject *document(const QString &file) const;
    EditorContext enterBuildContext();
    void restoreBuildContext(const EditorContext &context);
    void selectView(QObject *view);
    void start();
    static BuildSnapshot capture(const Job &job);
    bool retained(const QString &key) const;
    QJsonObject attribution(const QString &key,QJsonObject result) const;
    void retryChangedInputs(const QStringList &keys);
    static QJsonObject superseded();
    static QString absolute(const QString &name,const QString &directory);
    void addOutputs(const QString &directory,const QString &job,bool log,bool pdf);
    void trackOutputs(QProcess *process);
    QString changedOutput(const QList<Output> &outputs) const;
    static QJsonObject firstError(const QString &log,const QString &root);
    bool refreshPdf(const QString &pdf);
    void complete(const QString &problem={});
};
