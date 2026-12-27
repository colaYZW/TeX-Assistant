// GUI-side orchestration. Project access is scoped by the original send in
// backend/main.py. Paths and identity never come from a model-supplied root.
bool projectUndoRunning=false;
using EditorDone=std::function<void(const QJsonObject&)>;
static QJsonObject projectError(const QString &message){
    return {{"ok",false},{"error",message.isEmpty()?QString("未收到项目文件回执，请检查文件。"):message}};
}
QJsonObject fileOperation(const QJsonObject &context,const QJsonArray &files)const{
    const auto file=context.value("file").toString();
    const auto main=context.value("projectMain").toString(file);
    QJsonArray opened;
    QDir root=QFileInfo(main).absoluteDir();
    for(const auto &entry:files){
        const auto name=entry.toObject().value("path").toString();
        if(name.isEmpty() || !QDir::isRelativePath(name) || name.contains(':') ||
           QDir::fromNativeSeparators(name).split('/').contains(".."))continue;
        const auto path=QDir::cleanPath(root.absoluteFilePath(QDir::fromNativeSeparators(name)));
        if(editorBuild->isOpen(path))opened.append(path);
    }
    return {{"document",file},{"main",main},{"opened",opened}};
}
bool projectIsCurrent(const QJsonObject &context)const{
    const auto file=context.value("file").toString();
    if(file.isEmpty() || file!=currentFile() || documentKey!=fileKey(file))return false;
    const auto main=context.value("projectMain").toString();
    const auto live=editorBuild->currentRoot();
    return !main.isEmpty() && fileKey(live.isEmpty()?file:live)==fileKey(main);
}
// Keep only a ticket, receipt identity, state and content digests while a
// project operation is in flight. Never serialize an editor buffer as a journal.
QHash<QString,QSet<QString>> mixedProjectKeys;
static QString stageKey(const QString &key){return "projectStage/"+key.section('/',-1);}
static QJsonObject projectBodyReverted(QJsonObject result){
    if(!result.contains("projectBeforeHash"))
        result.insert("projectBeforeHash",result.value("saveCheck").toObject().value("before"));
    result.insert("state","filesPending");
    result.insert("detail","正文已撤回，项目文件仍保留。可核对引用后恢复文件。");
    for(const auto field:{"undo","afterHash","build","saveCheck","savedHash","failed"})result.remove(field);
    return result;
}
static QJsonObject recoveredProject(QJsonObject receipt){
    receipt.insert("state","reverted");
    receipt.insert("detail","本轮项目文件已恢复。");
    for(const auto field:{"projectReceipt","projectStage","undo","afterHash","build","saveCheck","savedHash"})
        receipt.remove(field);
    return receipt;
}
void trackMixedReceipt(const QString &key,const QJsonObject &receipt){
    if(!receipt.value("onlyFiles").toBool() && !receipt.value("projectBeforeHash").toString().isEmpty() &&
       !receipt.value("projectReceipt").toObject().value("id").toString().isEmpty())
        mixedProjectKeys[receipt.value("file").toString()].insert(key);
}
void refreshSavedProjectEdits(const QString &file){
    if(quitting || projectUndoRunning || !mixedProjectKeys.contains(file))return;
    const auto body=diskTex(file);
    if(body.isNull())return;
    const auto keys=mixedProjectKeys.value(file);
    for(const auto &key:keys){
        const auto receipt=readEditReceipt(key);
        if(receipt.value("state")=="saved" && projectBodyIsUndone(receipt,body))
            updateEditReceipt(key,projectBodyReverted(receipt));
        if(receipt.value("state")!="saved" && receipt.value("state")!="pending")mixedProjectKeys[file].remove(key);
    }
    diagnostic();
}
QJsonObject readProjectManifest(const QJsonObject &stage)const{
    const auto token=stage.value("projectStage").toString();
    static const QRegularExpression idPattern(R"(\A[a-f0-9]{32}\z)");
    if(!idPattern.match(token).hasMatch())return {};
    const auto state=QFileInfo(preferences->fileName()).canonicalPath();
    if(state.isEmpty())return {};
    const auto file=state+"/project-undo/"+token+"/manifest.json";
    if(QFileInfo(file).canonicalFilePath().compare(file,Qt::CaseInsensitive)!=0)return {};
    QFile manifest(file);
    if(!manifest.open(QIODevice::ReadOnly) || manifest.size()>192*1024)return {};
    const auto data=QJsonDocument::fromJson(manifest.readAll()).object();
    const auto receipt=data.value("receipt").toObject();
    const auto project=QFileInfo(stage.value("projectMain").toString()).canonicalPath();
    if(project.isEmpty() || receipt.value("id")!=token ||
       QDir::fromNativeSeparators(data.value("root").toString()).compare(project,Qt::CaseInsensitive)!=0)return {};
    return receipt;
}
QJsonObject interruptedProject(QJsonObject stage,const QJsonObject &ticket)const{
    QJsonArray names;
    for(const auto &row:ticket.value("files").toArray())names.append(row.toObject().value("path"));
    stage.insert("projectReceipt",ticket);
    stage.insert("projectFiles",names);
    stage.insert("state","recovery");
    stage.insert("detail","项目操作中断。请先核对正文和项目文件，再选择恢复文件。");
    return stage;
}
QJsonObject inspectProjectReceipt(const QString &key,QJsonObject saved){
    // Called only for a loaded reply. Do not enumerate unrelated settings or
    // automatically write, delete, reapply or rebuild anything on startup.
    if(saved.isEmpty() && !writing && preferences->contains(stageKey(key))){
        const auto stage=QJsonDocument::fromJson(preferences->value(stageKey(key)).toByteArray()).object();
        const auto ticket=readProjectManifest(stage);
        if(!ticket.isEmpty()){
            saved=interruptedProject(stage,ticket);
            persistEditReceipt(key,saved);
        }
    }
    if(saved.value("projectReceipt").toObject().value("id").toString().isEmpty())return saved;
    trackMixedReceipt(key,saved);
    if(!writing && !projectUndoRunning && !saved.value("onlyFiles").toBool() && saved.value("state")=="saved"){
        const auto body=diskTex(saved.value("file").toString());
        if(!body.isNull() && projectBodyIsUndone(saved,body)){
            saved=projectBodyReverted(saved);
            persistEditReceipt(key,saved);
        }
    }
    return saved;
}
void restoreProjectFiles(const QJsonObject &context,const QJsonObject &ticket,EditorDone done){
    const auto files=ticket.value("files").toArray();
    auto params=fileOperation(context,files);
    params.insert("projectReceipt",ticket);
    params.insert("recoverFiles",context.value("state")=="filesPending" || context.value("state")=="recovery");
    QJsonArray removed;
    for(const auto &row:files)if(row.toObject().value("before").isNull())removed.append(row.toObject().value("path"));
    const auto restore=[this,context,params,done]{
        if(!projectIsCurrent(context)){done(projectError("当前文稿已切换，项目文件保留。"));return;}
        backend->call("projectUndo",params,[done](const QJsonObject &result,const QString &error){
            done(error.isEmpty()?result:projectError(error));
        });
    };
    if(removed.isEmpty()){restore();return;}
    const auto root=QFileInfo(context.value("projectMain").toString()).absolutePath();
    requestHost("projectCheck",{{"folder",root},{"removed",removed}},[done,restore](const QJsonObject &checked){
        if(!checked.value("checked").toBool() || !checked.value("ok").toBool()){
            done(projectError(checked.value("error").toString("无法核对项目文件引用。")));return;
        }
        restore();
    });
}
void applyProjectTransaction(const QJsonObject &request,EditorDone done){
    const auto context=request.value("context").toObject();
    if(!context.contains("projectOutputs")){requestHost("apply",request,done);return;}
    const auto key=request.value("projectKey").toString();
    if(key.isEmpty() || !projectIsCurrent(context)){
        done(projectError("主文稿或当前文件已变化，未写入项目。"));return;
    }
    const auto files=context.value("projectOutputs").toArray();
    const auto token=QUuid::createUuid().toString(QUuid::Id128);
    auto payload=fileOperation(context,files);
    payload.insert("files",files);
    payload.insert("threadId",request.value("projectThread"));
    payload.insert("turnId",context.value("projectTurn"));
    payload.insert("clientMessageId",context.value("projectClient"));
    payload.insert("projectOperationId",token);
    const bool only=request.value("edits").toArray().isEmpty();
    auto editor=request;
    auto reduced=context;
    reduced.remove("projectOutputs");
    editor.insert("context",reduced);
    const auto commit=[this,context,payload,editor,only,done,key,token]{
        const auto file=context.value("file").toString();
        const auto disk=diskTex(file);
        if(disk.isNull() || !projectIsCurrent(context)){done(projectError("无法核对源文件，未写入项目。"));return;}
        QJsonObject stage{{"file",file},{"projectMain",context.value("projectMain")},{"projectStage",token},
            {"projectBeforeHash",editorHash(disk)},{"onlyFiles",only}};
        preferences->setValue(stageKey(key),QJsonDocument(stage).toJson(QJsonDocument::Compact));
        preferences->sync();
        if(preferences->status()!=QSettings::NoError){
            done(projectError("无法保存恢复记录，未写入项目。"));return;
        }
        const auto finish=[this,key,done](const QJsonObject &result){
            done(result);
            if(preferences->status()==QSettings::NoError)preferences->remove(stageKey(key));
        };
        backend->call("projectCommit",payload,[this,context,editor,only,finish,stage,key](const QJsonObject &reply,const QString &error){
            if(!error.isEmpty() || !reply.value("ok").toBool()){
                auto failure=projectError(error);
                const auto committed=readProjectManifest(stage);
                if(!committed.isEmpty())failure.insert("recoveryReceipt",interruptedProject(stage,committed));
                finish(failure);return;
            }
            const auto receipt=reply.value("projectReceipt").toObject();
            const auto after=[this,context,reply,receipt,only,finish,stage,key](QJsonObject result){
                if(result.value("ok").toBool()){
                    result.insert("projectFiles",reply.value("projectFiles"));
                    result.insert("projectReceipt",receipt);
                    result.insert("onlyFiles",only);
                    if(!only && !receipt.value("id").toString().isEmpty())
                        mixedProjectKeys[context.value("file").toString()].insert(key);
                    finish(result);return;
                }
                if(receipt.value("id").toString().isEmpty()){finish(result);return;}
                restoreProjectFiles(context,receipt,[this,finish,result,stage,receipt](const QJsonObject &ack)mutable{
                    if(!ack.value("ok").toBool()){
                        auto recovery=interruptedProject(stage,receipt);
                        recovery.insert("detail",result.value("error").toString()+" 文件未恢复。"+ack.value("error").toString());
                        result.insert("recoveryReceipt",recovery);
                    }
                    finish(result);
                });
            };
            if(!projectIsCurrent(context)){
                after(projectError("生成期间切换了主文稿，取消本轮写入。"));return;
            }
            if(only){after({{"ok",true}});return;}
            requestHost("apply",editor,after);
        });
    };
    if(only){commit();return;}
    requestHost("validateEdit",editor,[done,commit](const QJsonObject &result){
        if(result.value("checked").toBool() && result.value("ok").toBool())commit();
        else done(result.value("ok").toBool()?projectError("请重开 TeXstudio 以加载新版文稿接口。"):result);
    });
}
void undoProjectEdit(MessageWidget *message,const QJsonObject &receipt,const QString &key){
    if(projectUndoRunning || writing || !ready)return;
    const auto guarded=QPointer<MessageWidget>(message);
    const auto file=receipt.value("file").toString();
    const auto ticket=receipt.value("projectReceipt").toObject();
    const auto files=ticket.value("files").toArray();
    projectUndoRunning=true;busy=true;replyPhase=ReplyPhase::Applying;updateControls();
    const auto finish=[this,guarded,key,receipt,file](const QString &error){
        if(error.isEmpty()){
            updateEditReceipt(key,recoveredProject(receipt));
            preferences->remove(stageKey(key));
            mixedProjectKeys[file].remove(key);
            checkSavedReceipts(file);
            watchMixedSource(file);
        }else{
            auto current=readEditReceipt(key);
            if(current.value("state")=="filesPending" || current.value("state")=="recovery"){
                current.insert("detail","项目文件保留。"+error);
                updateEditReceipt(key,current);
            }else if(guarded)showEditProblem(guarded,error);
        }
        projectUndoRunning=false;busy=false;replyPhase=ReplyPhase::Idle;
        updateControls();drainWrites();stopIfHidden();
    };
    requestHost("buildContext",{},[this,receipt,ticket,files,file,key,finish](const QJsonObject &state){
        if(!state.value("ok").toBool() || !projectIsCurrent(receipt)){
            finish("请先切回本轮的原始项目。");return;
        }
        auto params=fileOperation(receipt,files);
        params.insert("projectReceipt",ticket);
        params.insert("recoverFiles",receipt.value("state")=="filesPending" || receipt.value("state")=="recovery");
        backend->call("projectVerify",params,[this,receipt,ticket,file,key,finish](const QJsonObject &ok,const QString &error){
            if(!error.isEmpty() || !ok.value("ok").toBool() || !projectIsCurrent(receipt)){
                finish(error.isEmpty()?QString("项目已变化，未执行撤销。"):error);return;
            }
            const auto restore=[this,receipt,ticket,finish]{
                restoreProjectFiles(receipt,ticket,[finish](const QJsonObject &result){
                    finish(result.value("ok").toBool()?QString():result.value("error").toString("文件恢复未确认。"));
                });
            };
            if(receipt.value("onlyFiles").toBool()){
                auto partial=receipt;
                partial.insert("state","recovery");
                partial.insert("detail","正在恢复项目文件，请核对文件后再继续。");
                persistEditReceipt(key,partial);
                if(preferences->status()!=QSettings::NoError){
                    finish("恢复记录无法写入，未执行撤销。");return;
                }
                restore();return;
            }
            requestHost("capture",{},[this,receipt,file,key,finish,restore](const QJsonObject &capture){
                const auto snapshot=capture.value("context").toObject();
                if(!capture.value("ok").toBool() || snapshot.value("file")!=file || !snapshot.contains("document")){
                    finish("无法核对当前文稿，未执行撤销。");return;
                }
                const auto body=snapshot.value("document").toString();
                const auto hash=editorHash(body);
                const auto disk=diskTex(file);
                if(disk.isNull()){finish("未能读取磁盘正文，文件保留。");return;}
                const bool recovering=receipt.value("state")=="filesPending" || receipt.value("state")=="recovery";
                const bool bodyReverted=projectBodyIsUndone(receipt,body);
                if(recovering || bodyReverted){
                    if(!bodyReverted || body!=disk){
                        finish("请先核对正文，保存已撤回的版本，再恢复文件。");return;
                    }
                    restore();return;
                }
                const auto undo=EditReceipt::undoRequest(receipt,body,hash==receipt.value("afterHash").toString());
                if(undo.isEmpty()){finish("文稿已变化，无法唯一定位本轮改动。项目文件保留。");return;}
                const bool saved=receipt.value("state")=="saved";
                if(saved && disk!=body){
                    finish("文稿还有其他未保存的编辑，请保存后再一并撤销正文与项目文件。");return;
                }
                requestHost("apply",undo,[this,key,receipt,undo,finish,restore,saved](const QJsonObject &change){
                    if(!change.value("ok").toBool()){finish(change.value("error").toString("编辑器未确认撤销。"));return;}
                    if(attachContext)refreshSelectionAfterEdit(change.value("source").toObject(),change);
                    auto partial=projectBodyReverted(receipt);
                    partial.insert("projectBeforeHash",editorHash(change.value("documentAfter").toString()));
                    // Durably split the two undo phases before saving source.
                    // A retry can now restore files without undoing the text twice.
                    persistEditReceipt(key,partial);
                    if(preferences->status()!=QSettings::NoError){
                        finish("恢复记录无法写入，项目文件尚未撤销。");return;
                    }
                    if(saved && saveCleanDirectEdit(undo.value("context").toObject(),change)!=EditSave::Saved){
                        finish("编辑器已撤回，保存尚未确认。请先保存再恢复文件。");return;
                    }
                    restore();
                });
            });
        });
    });
}
