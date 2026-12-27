// Included in SidebarController. Generation is per conversation, editor writes
// are serialized on the GUI thread. A parked conversation has no message widgets.
static QString receiptKey(const QString &thread,const QString &turn,const QString &text){
    return "editResults/"+editorHash(thread+"/"+turn+"/"+text);
}
static QString backgroundKey(const BackgroundTurn &state){
    return receiptKey(state.thread,state.turn,state.origin.finalText);
}
static QByteArray planSignature(const QJsonObject &plan){
    return EditOrigin::hash({{"token",plan.value("token")},{"edits",plan.value("edits")},{"files",plan.value("files")}});
}
void rememberPriorPlans(BackgroundTurn &state)const{
    if(state.token.isEmpty())return;
    const auto hash=editorHash(state.request.value("text").toString());
    matchBufferedPlan({},{},hash,&state.priorPlans);
    for(auto *message:std::as_const(messageItems)){
        if(!message->final || message->role!="assistant" || message->turnId==state.turn ||
           editBlockOffset(message->text)<0)continue;
        const auto plan=texstudioEdit(message->text);
        if(!plan.value("token").toString().isEmpty())state.priorPlans.insert(planSignature(plan));
        if(!message->editResult.isEmpty() && message->editResult.value("requestHash")!=hash)
            state.priorPlans.insert(QCryptographicHash::hash(message->text.toUtf8(),QCryptographicHash::Sha256));
    }
}
void backgroundFailure(const BackgroundTurn &state,const QString &detail,int line=0,const QString &verified={}){
    const auto key=backgroundKey(state);
    if(!readEditReceipt(key).isEmpty())return;
    QJsonObject receipt{{"state","failed"},{"failed",true},{"detail",detail},
        {"request",state.request},{"file",state.context.value("file")}};
    if(line>0)receipt.insert("line",line);
    if(!verified.isEmpty()){
        receipt.insert("verifiedSource",verified);
        receipt.insert("wholeDocument",state.context.value("editDocument").toBool());
        const auto targets=EditorPlan::retryTargets(texstudioEdit(state.origin.finalText),state.context);
        if(!targets.isEmpty())receipt.insert("verifiedTargets",targets);
    }
    tabResults.insert(state.document+"/"+state.thread,"failed");
    updateEditReceipt(key,receipt);
    refreshTabs();
}
void completeBackground(const BackgroundTurn &state,const QString &status){
    const auto owner=state.document+"/"+state.thread;
    const bool cancelled=state.cancelled || status=="interrupted";
    tabResults.insert(owner,cancelled?"idle":status=="completed"?"done":"failed");
    if(cancelled || status!="completed" || state.token.isEmpty() || state.origin.cancelledByUser ||
       state.origin.finalItem.isEmpty() || quitting)return;
    if(!state.origin.confirmed){
        // Delivery must be confirmed by ID before this editor grant is usable.
        recordBackgroundDelivery(state,state.clientId,false);
        tabResults.insert(owner,"failed");
        return;
    }
    if(!readEditReceipt(backgroundKey(state)).isEmpty())return;
    const bool review=texstudioEdit(state.origin.finalText).value("action")=="review";
    if(fileKey(currentFile())!=state.document || documentKey!=state.document || review){
        // Never activate a different document, or convert a review into a write.
        deferredEdits.insert(owner,state);
        if(!review && !deferredOrder.contains(owner))deferredOrder.append(owner);
        return;
    }
    applyBackground(state);
}
void applyBackground(const BackgroundTurn &state){
    const auto &origin=state.origin;
    if(!origin.matchesText(state.thread,state.turn,state.clientId,documentKey,state.context,origin.finalText) ||
       origin.ambiguous || fileKey(state.context.value("file").toString())!=documentKey ||
       fileKey(currentFile())!=documentKey){
        backgroundFailure(state,"当前回复与原对话、轮次或文稿快照不一致，未应用修改。");return;
    }
    const auto plan=texstudioEdit(origin.finalText);
    const auto problem=origin.projectProblem(plan);
    if(!problem.isEmpty()){backgroundFailure(state,problem);return;}
    if(plan.value("action")!="apply"){
        backgroundFailure(state,"修改方案格式不完整，请重新生成完整的修改方案。");return;
    }
    const auto tag=plan.value("token").toString();
    if((!tag.isEmpty() && state.request.value("supersededEditorTokens").toArray().contains(tag)) ||
       (tag!=state.token && state.priorPlans.contains(tag.isEmpty()?origin.finalHash:planSignature(plan)))){
        backgroundFailure(state,"已拦截历史方案或补充指令之前的修改。");return;
    }
    prepareVerifiedEdit(nullptr,plan,state.context,ParkedEdit::create(state));
}
void scheduleDocumentEdits(){
    // A document can be revisited with a different tab selected. Process its
    // other completed edits without waiting for the user to open that chat.
    const auto order=deferredOrder;
    for(const auto &key:order){
        const auto state=deferredEdits.value(key);
        if(state.document!=documentKey || fileKey(currentFile())!=documentKey)continue;
        deferredEdits.remove(key);
        deferredOrder.removeAll(key);
        if(readEditReceipt(backgroundKey(state)).isEmpty())applyBackground(state);
    }
}
void drainWrites(){
    if(quitting || writing || projectUndoRunning || editTransactions.isEmpty())return;
    if(hostCallback || runningHostMacro || editorBuild->changingContext()){
        if(!drainScheduled){
            drainScheduled=true;
            QTimer::singleShot(40,this,[this]{drainScheduled=false;drainWrites();});
        }
        return;
    }
    writing=true;
    auto next=editTransactions.dequeue();
    next();
}
void writeInOrder(const QJsonObject &request,std::function<void(const QJsonObject &)> callback){
    editTransactions.enqueue([this,request,callback=std::move(callback)]{
        applyProjectTransaction(request,[this,callback](const QJsonObject &result){
            callback(result);
            writing=false;
            drainWrites();
        });
    });
    drainWrites();
}
