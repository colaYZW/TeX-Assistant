#include "build_integration.h"

SidebarBuild::SidebarBuild(QMainWindow *window,EditorBridgeAction *bridge,QObject *parent)
    :QObject(parent),window(window),bridge(bridge){ }

bool SidebarBuild::contains(const QString &receipt) const {
    if(active.receipts.contains(receipt))return true;
    for(const auto &job:pending)if(job.receipts.contains(receipt))return true;
    return false;
}

bool SidebarBuild::changingContext() const {return switchingContext;}

void SidebarBuild::enqueue(const QString &receipt,const QString &file,const QJsonObject &build){
    if(contains(receipt))return;
    const auto root=build.value("root").toString();
    const auto canonical=QFileInfo(root).canonicalFilePath();
    if(canonical.isEmpty() || !QFileInfo(canonical).isFile()){
        emit updated({receipt},{{"state","failed"},{"detail","找不到这轮修改所属的 TeXstudio 主文稿。"}});
        return;
    }
    auto match=std::find_if(pending.begin(),pending.end(),[&canonical](const Job &job){
        return job.root.compare(canonical,Qt::CaseInsensitive)==0;
    });
    if(match==pending.end()){
        Job job;
        job.root=canonical;
        pending.append(job);
        match=std::prev(pending.end());
    }
    match->source=file;
    match->line=build.value("lineForBuild").toInt();
    match->logHint=build.value("logHint").toString();
    match->receipts.append(receipt);
    Target target;
    target.source=QDir::cleanPath(file);
    target.retry=build.value("manualRetry").toBool();
    for(const auto &value:build.value("inputFiles").toArray()){
        const auto path=value.toString();
        if(!path.isEmpty())target.inputs.append(QDir::cleanPath(path));
    }
    match->targets.insert(receipt,target);
    // Let two nearly simultaneous saves share one build of the latest source.
    // A fixed window from the first request cannot be extended by later edits.
    // A running build remains separate: it may have read the previous file.
    schedule(600);
}

void SidebarBuild::schedule(int delay){
    if(scheduled || pending.isEmpty() || !active.receipts.isEmpty())return;
    scheduled=true;
    QTimer::singleShot(delay,this,[this]{scheduled=false;start();});
}

SidebarBuild::BuildSnapshot SidebarBuild::capture(const Job &job){
    // Hash actual saved inputs, not timestamps (two saves can fit within
    // one filesystem clock tick). Read no files outside this TeX project.
    BuildSnapshot result;
    const auto base=QFileInfo(job.root).absolutePath();
    const auto prefix=QDir::cleanPath(base)+"/";
    QStringList work{job.root};
    for(const auto &key:job.receipts){
        const auto &target=job.targets.value(key);
        work.append(target.source);
        work.append(target.inputs);
    }
    static const QRegularExpression include(
        R"(\\(?:input|include|subfile)\s*\{([^{}\\%#\r\n]+)\})");
    qint64 budget=128*1024*1024;
    QSet<QString> seen;
    while(!work.isEmpty()){
        const auto path=QDir::cleanPath(work.takeFirst());
        if(seen.contains(path))continue;
        seen.insert(path);
        const QFileInfo info(path);
        const auto canonical=info.canonicalFilePath();
        if(!canonical.startsWith(prefix,Qt::CaseInsensitive) || !info.isFile() ||
           seen.size()>128 || info.size()>budget){
            result.valid=false;
            break;
        }
        QFile file(canonical);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if(!file.open(QIODevice::ReadOnly)||!hash.addData(&file)){
            result.valid=false;
            break;
        }
        budget-=info.size();
        result.hashes.insert(path,hash.result());
        // Observe literal TeX dependencies, including an author-edited child
        // which has no Codex receipt. Never run TeX or expand macros here.
        if(info.suffix().compare("tex",Qt::CaseInsensitive)!=0 || info.size()>8*1024*1024)continue;
        if(!file.seek(0)){result.valid=false;break;}
        const auto source=QString::fromUtf8(file.readAll());
        auto matches=include.globalMatch(source);
        while(matches.hasNext()){
            const auto match=matches.next();
            auto name=match.captured(1).trimmed();
            if(name.isEmpty() || !QDir::isRelativePath(name) || name.contains(':'))continue;
            if(QFileInfo(name).suffix().isEmpty())name+=".tex";
            if(!name.endsWith(".tex",Qt::CaseInsensitive))continue;
            for(const auto &dir:{base,info.absolutePath()}){
                const auto child=absolute(name,dir);
                if(!child.startsWith(prefix,Qt::CaseInsensitive) || !QFileInfo(child).isFile())continue;
                if(!seen.contains(child) && !work.contains(child))work.append(child);
                break;
            }
            if(work.size()>128){result.valid=false;break;}
        }
        if(!result.valid)break;
    }
    if(result.valid){
        QCryptographicHash digest(QCryptographicHash::Sha256);
        for(auto it=result.hashes.cbegin();it!=result.hashes.cend();++it){
            digest.addData(it.key().toUtf8());digest.addData(it.value());
        }
        result.inputHash=QString::fromLatin1(digest.result().toHex());
    }
    return result;
}

bool SidebarBuild::retained(const QString &key)const{
    return !retainsEdit || retainsEdit(key,active.targets.value(key).source);
}

QJsonObject SidebarBuild::attribution(const QString &key,QJsonObject result)const{
    result.insert("buildId",snapshot.id);
    result.insert("inputHash",snapshot.inputHash);
    const auto target=active.targets.value(key);
    result.insert("sourceHash",QString::fromLatin1(snapshot.hashes.value(target.source).toHex()));
    return result;
}

QJsonObject SidebarBuild::superseded(){
    return {{"state","superseded"},{"detail","本轮修改已被后续编辑替代或无法核实，未将 PDF 归入本轮。"},
            {"pdf",QJsonValue::Null},{"previewRefreshRequested",false}};
}

void SidebarBuild::retryChangedInputs(const QStringList &keys){
    // A later sidebar turn may already have requested the same master.
    // Reuse that pending job, keeping its more recent editor context.
    auto match=std::find_if(pending.begin(),pending.end(),[this](const Job &job){
        return job.root.compare(active.root,Qt::CaseInsensitive)==0;
    });
    if(match==pending.end()){
        Job job;
        job.root=active.root;job.source=active.source;
        job.logHint=active.logHint;job.line=active.line;
        pending.append(job);
        match=std::prev(pending.end());
    }
    for(const auto &key:keys){
        auto target=active.targets.value(key);
        ++target.retries;
        match->receipts.append(key);
        match->targets.insert(key,target);
    }
}

QObject *SidebarBuild::document(const QString &file) const {
    auto *documents=bridge->documents();
    if(!documents)return nullptr;
    if(file.isEmpty())return documents->property("currentDocument").value<QObject*>();
    const auto method=documents->metaObject()->method(
        documents->metaObject()->indexOfMethod("findDocument(QString,bool)"));
    if(!method.isValid())return nullptr;
    QVariant result(method.returnMetaType());
    const bool checkTemporaryNames=false;
    if(!method.invoke(documents,Qt::DirectConnection,QGenericReturnArgument(method.typeName(),result.data()),
                      QGenericArgument("QString",&file),QGenericArgument("bool",&checkTemporaryNames)))return nullptr;
    return result.value<QObject*>();
}

static QString localTeXRoot(const QString &file,const QString &hint){
    auto name=QDir::fromNativeSeparators(hint.trimmed());
    if(name.startsWith('"') && name.endsWith('"') && name.size()>1)name=name.mid(1,name.size()-2);
    const QFileInfo source(file);
    if(name.isEmpty() || name.startsWith("//") || file.isEmpty() || file.startsWith("//") ||
       !source.isAbsolute() || !source.isFile() || source.canonicalFilePath().compare(
           source.absoluteFilePath(),Qt::CaseInsensitive)!=0)return {};
    const QFileInfo root(QDir::cleanPath(source.absoluteDir().absoluteFilePath(name)));
    const auto path=root.absoluteFilePath(),base=root.absolutePath();
    if(root.suffix().compare("tex",Qt::CaseInsensitive)!=0 || QDir(base).isRoot() ||
       base.compare(QDir::homePath(),Qt::CaseInsensitive)==0 || path.startsWith("//") ||
       !source.absoluteFilePath().startsWith(base+'/',Qt::CaseInsensitive) ||
       !root.isFile() || root.canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0)return {};
    return path;
}

QString EditorBridgeAction::explicitRoot(const QString &file,const QString &hint){
    lastSource=file;
    lastHint=hint;
    return hint.isEmpty()?QString():localTeXRoot(file,hint);
}

QString EditorBridgeAction::rootForFile(const QString &file) const{
    if(file.isEmpty())return {};
    if(file==lastSource && !lastHint.isEmpty()){
        const auto root=localTeXRoot(file,lastHint);
        return root.isEmpty()?file:root;
    }
    QFile source(file);
    if(source.open(QIODevice::ReadOnly)){
        static const QRegularExpression directive(R"((?im)^[\t ]*%[\t ]*![\t ]*tex[\t ]+root[\t ]*=[\t ]*([^\r\n]+))");
        const auto match=directive.match(QString::fromUtf8(source.read(8192)));
        if(match.hasMatch()){
            const auto root=localTeXRoot(file,match.captured(1));
            return root.isEmpty()?file:root;
        }
    }
    return {};
}

QString SidebarBuild::currentRoot() const {
    QString name;
    QMetaObject::invokeMethod(window,"getCurrentFileName",Qt::DirectConnection,Q_RETURN_ARG(QString,name));
    const auto direct=bridge->rootForFile(name);
    if(!direct.isEmpty())return direct;
    QString root;
    if(auto *documents=bridge->documents())
        QMetaObject::invokeMethod(documents,"getCompileFileName",Qt::DirectConnection,Q_RETURN_ARG(QString,root));
    return QFileInfo(root).canonicalFilePath();
}

void SidebarBuild::selectView(QObject *view){
    if(!view)return;
    auto *viewWidget=qobject_cast<QWidget*>(view);
    if(!viewWidget)return;
    QWidget *editors=viewWidget->parentWidget();
    while(editors && !editors->inherits("Editors"))editors=editors->parentWidget();
    if(!editors)return;
    const auto type=QMetaType::fromName("LatexEditorView*");
    if(!type.isValid())return;
    // Use TeXstudio's own editor selection slot, including split editor groups.
    QAction selection;
    selection.setData(QVariant(type,&view));
    connect(&selection,SIGNAL(triggered()),editors,SLOT(setCurrentEditorFromAction()));
    selection.trigger();
}

SidebarBuild::EditorContext SidebarBuild::enterBuildContext(){
    EditorContext context;
    if(switchingContext || currentRoot().compare(active.root,Qt::CaseInsensitive)==0)return context;
    auto *current=document({});
    auto *target=document(active.source);
    if(!target || !target->property("editorView").value<QObject*>())target=document(active.root);
    context.previous=current?current->property("editorView").value<QObject*>():nullptr;
    context.target=target?target->property("editorView").value<QObject*>():nullptr;
    if(!context.previous || !context.target || context.previous==context.target)return {};
    switchingContext=true;
    context.entered=true;
    context.focus=QApplication::focusWidget();
    selectView(context.target);
    return context;
}

void SidebarBuild::restoreBuildContext(const EditorContext &context){
    if(!context.entered)return;
    auto *current=document({});
    if(current && context.target && context.previous && current->property("editorView").value<QObject*>()==context.target){
        selectView(context.previous);
        if(context.focus && context.focus->isVisible())context.focus->setFocus(Qt::OtherFocusReason);
    }
    switchingContext=false;
}

void SidebarBuild::start(){
    if(pending.isEmpty() || !active.receipts.isEmpty() || QCoreApplication::closingDown())return;
    // The saved job already owns its source and root. Bind the process manager
    // without consulting the current tab, which can belong to another paper.
    if((!bridge->buildManager() || !bridge->documents()) && prepareBridge && !prepareBridge()){
        schedule(100);
        return;
    }
    auto *buildManager=bridge->buildManager();
    bool occupied=false;
    if(buildManager &&
       QMetaObject::invokeMethod(buildManager,"waitingForProcess",Qt::DirectConnection,Q_RETURN_ARG(bool,occupied)) &&
       occupied){
        // This timer exists only while a saved edit is waiting for an existing build.
        schedule(200);
        return;
    }
    active=pending.takeFirst();
    QStringList removed;
    for(const auto &key:std::as_const(active.receipts)){
        const auto target=active.targets.value(key);
        if(!target.retry && !retained(key))removed.append(key);
    }
    for(const auto &key:std::as_const(removed)){
        active.receipts.removeAll(key);
        active.targets.remove(key);
    }
    if(!removed.isEmpty())emit updated(removed,superseded());
    if(active.receipts.isEmpty()){active={};schedule();return;}
    active.source=active.targets.value(active.receipts.last()).source;
    snapshot=capture(active);
    snapshot.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    if(!buildManager){complete("TeXstudio 的编译接口未加载。");return;}
    if(manager!=buildManager){
        if(manager)disconnect(manager,nullptr,this,nullptr);
        manager=buildManager;
        const auto sub=connect(manager,SIGNAL(beginRunningSubCommand(ProcessX*,QString,QString,RunCommandFlags)),
                               this,SLOT(watchProcess()));
        const auto end=connect(manager,SIGNAL(endRunningCommands(QString,bool,bool,bool)),this,SLOT(buildEnded()));
        if(!sub || !end){
            disconnect(manager,nullptr,this,nullptr);
            manager.clear();
            complete("无法读取 TeXstudio 的构建回执。");return;
        }
    }
    for(auto *process:manager->findChildren<QProcess*>(QString(),Qt::FindDirectChildrenOnly))observed.insert(process);
    startedAt=QDateTime::currentDateTime();
    const QFileInfo root(active.root),source(active.source);
    addOutputs(root.absolutePath(),root.completeBaseName(),true,true);
    if(!active.logHint.isEmpty())logs.append(Output(active.logHint));
    for(const auto &key:std::as_const(active.receipts))
        emit updated({key},attribution(key,{{"state","running"},{"detail",QJsonValue::Null}}));

    bool invoked=false,accepted=false;
    {
        QScopedValueRollback<bool> inLaunch(launching,true);
        const auto context=enterBuildContext();
        // Pass the saved root explicitly. TeXstudio expands its own command and options,
        // including the selected project's program directives and command chain.
        QMetaObject::invokeMethod(window,"setBuildButtonsDisabled",Qt::DirectConnection,Q_ARG(bool,true));
        invoked=QMetaObject::invokeMethod(manager,"runCommandAsync",Qt::DirectConnection,
            Q_RETURN_ARG(bool,accepted),Q_ARG(QString,QStringLiteral("txs:///compile")),
            Q_ARG(QFileInfo,root),Q_ARG(QFileInfo,source),Q_ARG(int,active.line));
        restoreBuildContext(context);
    }
    if(!invoked || !accepted){
        complete("TeXstudio 未启动编译，请检查编译命令。");
    }else if(observed.isEmpty() && !ending){
        complete("TeXstudio 的编译命令没有启动可跟踪的进程。");
    }
}

QString SidebarBuild::absolute(const QString &name,const QString &directory){
    return QDir::cleanPath(QDir(directory).absoluteFilePath(name));
}

void SidebarBuild::addOutputs(const QString &directory,const QString &job,bool log,bool pdf){
    if(log)logs.append(Output(absolute(job+".log",directory)));
    if(pdf)pdfs.append(Output(absolute(job+".pdf",directory)));
}

void SidebarBuild::trackOutputs(QProcess *process){
    const auto args=process->arguments();
    const auto work=process->workingDirectory().isEmpty()?QFileInfo(active.root).absolutePath():process->workingDirectory();
    auto job=QFileInfo(active.root).completeBaseName();
    auto out=work,aux=QString();
    for(qsizetype i=0;i<args.size();++i){
        const auto argument=args[i];
        if(!argument.startsWith('-'))continue;
        const auto equal=argument.indexOf('=');
        auto option=argument.left(equal<0?argument.size():equal);
        while(option.startsWith('-'))option.remove(0,1);
        QString *target=nullptr;
        if(option=="jobname" || option=="job-name")target=&job;
        if(option=="output-directory" || option=="outdir")target=&out;
        if(option=="aux-directory" || option=="auxdir")target=&aux;
        if(!target)continue;
        if(equal>=0)*target=argument.mid(equal+1);
        else if(i+1<args.size())*target=args[++i];
    }
    addOutputs(absolute(out,work),job,true,true);
    if(!aux.isEmpty())addOutputs(absolute(aux,work),job,true,false);
}

QString SidebarBuild::changedOutput(const QList<Output> &outputs) const {
    for(const auto &output:outputs){
        if(output.changed() && QFileInfo(output.file).lastModified()>=startedAt.addMSecs(-1000))
            return output.file;
    }
    return {};
}

QJsonObject SidebarBuild::firstError(const QString &log,const QString &root){
    QFile file(log);
    if(!file.open(QIODevice::ReadOnly))return {};
    const auto raw=file.read(512*1024);
    auto text=QString::fromUtf8(raw);
    if(text.contains(QChar::ReplacementCharacter))text=QString::fromLocal8Bit(raw);
    static const QRegularExpression location(
        R"(^(.+\.(?:tex|sty|cls|ltx|cfg|def|bbl)):(\d+):\s*(.+)$)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression context(R"rx(\(\s*(?:"([^"]+)"|([^()\s]+))|\))rx");
    static const QRegularExpression lineNumber(R"(^l\.(\d+)\b)");
    QStringList stack{root};
    const auto directory=QFileInfo(root).absolutePath();
    QJsonObject result;
    int following=0;
    for(const auto &line:text.split('\n')){
        const auto at=location.match(line);
        if(at.hasMatch() && result.isEmpty()){
            return {{"detail",at.captured(3).trimmed().left(500)},
                    {"errorFile",absolute(at.captured(1).trimmed(),directory)},{"line",at.captured(2).toInt()}};
        }
        if(!result.isEmpty()){
            const auto number=lineNumber.match(line);
            if(number.hasMatch()){result.insert("line",number.captured(1).toInt());break;}
            if(++following>=12 || line.startsWith("! "))break;
            continue;
        }
        if(line.startsWith("! ")){
            QString source=root;
            for(auto it=stack.crbegin();it!=stack.crend();++it)if(!it->isEmpty()){source=*it;break;}
            result={{"detail",line.mid(2).trimmed().left(500)},{"errorFile",source}};
            continue;
        }
        auto matches=context.globalMatch(line);
        while(matches.hasNext()){
            const auto match=matches.next();
            if(match.captured()=="(" || match.captured().startsWith('(')){
                const auto name=match.captured(1).isEmpty()?match.captured(2):match.captured(1);
                const auto candidate=absolute(name,directory);
                stack.append(!name.isEmpty() && QFileInfo(candidate).isFile()?candidate:QString());
            }else if(stack.size()>1)stack.removeLast();
        }
    }
    return result;
}

bool SidebarBuild::refreshPdf(const QString &pdf){
    const auto path=QFileInfo(pdf).canonicalFilePath();
    if(path.isEmpty())return false;
    bool requested=false;
    const auto reload=[&path,&requested](QObject *object){
        if(!object->inherits("PDFDocument"))return;
        const auto file=object->property("fileName").toString();
        if(QFileInfo(file).canonicalFilePath()==path &&
           QMetaObject::invokeMethod(object,"reloadWhenIdle",Qt::DirectConnection))requested=true;
    };
    for(auto *viewer:window->findChildren<QMainWindow*>())reload(viewer);
    for(auto *viewer:QApplication::topLevelWidgets())if(viewer!=window)reload(viewer);
    return requested;
}

void SidebarBuild::complete(const QString &problem){
    if(active.receipts.isEmpty())return;
    const auto log=changedOutput(logs);
    auto result=log.isEmpty()?QJsonObject():firstError(log,active.root);
    const auto detail=problem.isEmpty()?firstExitError:problem;
    if(!detail.isEmpty() && !result.contains("detail"))result.insert("detail",detail);
    const bool failed=result.contains("detail") || !detail.isEmpty();
    result.insert("state",failed?"failed":"success");
    if(!log.isEmpty())result.insert("log",log);
    const auto latest=started?capture(active):BuildSnapshot{};
    const bool verified=started && snapshot.valid && latest.valid;
    const bool changed=verified && latest.inputHash!=snapshot.inputHash;
    if(!failed && verified && !changed){
        const auto pdf=changedOutput(pdfs);
        QFile output(pdf);
        if(!pdf.isEmpty() && output.open(QIODevice::ReadOnly) && output.read(5)=="%PDF-"){
            output.close();
            result.insert("pdf",pdf);
            result.insert("previewRefreshRequested",refreshPdf(pdf));
        }else{
            result.insert("state","unverified");
            result.insert("detail","编译命令已结束，尚未检测到本轮生成的 PDF。请检查输出目录和编译日志。");
        }
    }else if(!failed && !verified){
        result.insert("state","unverified");
        result.insert("detail","无法核对全部编译输入，尚未确认 PDF 对应版本。");
    }
    QStringList retry;
    QMap<QString,QJsonObject> results;
    for(const auto &key:std::as_const(active.receipts)){
        const auto target=active.targets.value(key);
        const bool matches=retained(key);
        auto current=result;
        if(!matches && !target.retry){
            current=superseded();
        }else if(changed){
            if(target.retries<1){
                retry.append(key);
                current={{"state","queued"},{"detail","编译期间文稿已保存，正在重新编译最新稿。"}};
            }else{
                current={{"state","unverified"},{"detail","最近一次编译期间文稿再次变化，请在保存后重新编译。"}};
            }
        }else if(!matches && target.retry && current.value("state")=="success"){
            current.insert("latestOnly",true);
            current.insert("detail","已编译最新稿，原修改已被替代或无法核实。");
        }
        results.insert(key,attribution(key,current));
    }
    if(!retry.isEmpty())retryChangedInputs(retry);
    for(const auto &connection:std::as_const(processConnections))disconnect(connection);
    processConnections.clear();
    active={};snapshot={};logs.clear();pdfs.clear();observed.clear();started=finished=0;ending=false;
    firstExitError.clear();
    if(manager)QMetaObject::invokeMethod(window,"setBuildButtonsDisabled",Qt::DirectConnection,Q_ARG(bool,false));
    for(auto it=results.cbegin();it!=results.cend();++it)emit updated({it.key()},it.value());
    schedule();
}

void SidebarBuild::watchProcess(){
    if(active.receipts.isEmpty() || !manager)return;
    for(auto *process:manager->findChildren<QProcess*>(QString(),Qt::FindDirectChildrenOnly)){
        if(observed.contains(process) || !process->inherits("ProcessX"))continue;
        observed.insert(process);
        processConnections.append(connect(process,&QObject::destroyed,this,[this,process]{observed.remove(process);}));
        processConnections.append(connect(process,&QProcess::started,this,[this,process]{
            ++started;
            trackOutputs(process);
        }));
        processConnections.append(connect(process,&QProcess::stateChanged,this,[this](QProcess::ProcessState state){
            if(state!=QProcess::NotRunning || launching)return;
            // TeXstudio handles log discovery and reruns in the process-finished callbacks.
            const auto context=enterBuildContext();
            if(context.entered)QTimer::singleShot(0,this,[this,context]{restoreBuildContext(context);});
        }));
        processConnections.append(connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,
            [this](int code,QProcess::ExitStatus status){
                ++finished;
                if(firstExitError.isEmpty() && (code!=0 || status!=QProcess::NormalExit))
                    firstExitError=status==QProcess::NormalExit?QString("编译命令退出码 %1。").arg(code):"编译进程异常退出。";
            }));
        processConnections.append(connect(process,&QProcess::errorOccurred,this,[this,process](QProcess::ProcessError error){
            if(error!=QProcess::FailedToStart)return;
            const auto problem=QString("编译器未能启动（%1）。").arg(process->errorString().left(350));
            QTimer::singleShot(0,this,[this,problem]{complete(problem);});
        }));
    }
}

void SidebarBuild::buildEnded(){
    if(active.receipts.isEmpty() || ending)return;
    ending=true;
    QTimer::singleShot(0,this,[this]{
        if(launching){ending=false;buildEnded();return;}
        if(started==0 || finished!=started)complete("未收到完整的编译回执，请检查 TeXstudio 构建日志。");
        else complete();
    });
}
