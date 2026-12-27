// One entry per submitted question. The queue owns the original capture, not
// whatever document, selection or draft happens to be visible at dispatch.
struct WaitingTask {
    QString key;
    QJsonObject params;
    BackgroundTurn state;
};
QList<WaitingTask> waitingTurns;
QHash<QString,QString> startingSlots; // document/slot -> client message ID until acknowledgement
bool slotPumpScheduled=false;
static constexpr int maxParallelTasks=3;
QPointer<MessageWidget> waitingBubble;

// A waiting request is local. Keep it visible without treating it as a
// delivered history item or locking the composer while the author types.
void syncWaitingBubble(int position){
    const auto client=outgoing.value("clientMessageId").toString();
    const bool show=position>=0 && waitingTurns.at(position).state.clientId==client &&
                    outgoing.value("state")=="slotWait" && !pendingUser;
    const auto id=QString("waiting-user-")+client;
    if(waitingBubble && (!show || waitingBubble->itemId!=id)){
        auto *old=waitingBubble.data();
        waitingBubble.clear();
        messageItems.remove(old->itemId);
        messageLayout->removeWidget(old);
        old->hide();
        old->deleteLater();
        if(messageLayout->count()==3)welcome->show();
    }
    if(show && !waitingBubble && !loadingHistory){
        waitingBubble=addMessage("user",outgoing.value("text").toString(),id,{},false,
                                 int(outgoing.value("images").toArray().size()));
        waitingBubble->setDeliveryStatus("等待空位");
        scrollBottom();
    }
}

int activeTaskCount()const{
    const bool foreground=(busy && replyPhase!=ReplyPhase::Applying) || pendingUser;
    return int(backgroundTurns.size())+(foreground?1:0);
}
int waitingIndex(const QString &key)const{
    for(int i=0;i<waitingTurns.size();++i)if(waitingTurns.at(i).key==key)return i;
    return -1;
}
bool isWaitingSlot(const QString &key)const{return waitingIndex(key)>=0;}
bool waitingOnThread(const QString &id)const{
    if(id.isEmpty())return false;
    for(const auto &task:waitingTurns)if(task.state.thread==id)return true;
    return false;
}
bool threadReserved(const QString &id)const{
    return (!id.isEmpty() && (backgroundTurns.contains(id) || writingThreads.contains(id) || waitingOnThread(id)));
}
QString pendingKey(const QString &client)const{return "@pending/"+client;}
void storeBackground(BackgroundTurn state,const QString &key){
    if(!state.awaiting.isEmpty())startingSlots.insert(key,state.awaiting);
    const auto identity=state.thread.isEmpty()?pendingKey(state.clientId):state.thread;
    backgroundTurns.insert(identity,state);
}
void markOutgoing(const QString &key,const QString &client,const QString &status){
    const auto path="outgoing/"+key;
    auto row=QJsonDocument::fromJson(preferences->value(path).toByteArray()).object();
    if(row.value("clientMessageId")!=client)return;
    row.insert("state",status);
    preferences->setValue(path,QJsonDocument(row).toJson(QJsonDocument::Compact));
    if(draftKey()==key && outgoing.value("clientMessageId")==client)outgoing=row;
    preferences->sync();
}
void returnWaitingTasks(){
    const auto tasks=std::exchange(waitingTurns,QList<WaitingTask>{});
    for(const auto &task:tasks)markOutgoing(task.key,task.state.clientId,"rejected");
}
void cancelWaitingTask(){
    const auto index=waitingIndex(draftKey());
    if(index<0 || outgoing.value("clientMessageId")!=waitingTurns[index].state.clientId)return;
    if(draftImages.size()+outgoing.value("images").toArray().size()>maximumImages){
        setStatus("请先移除部分草稿图片，再取回这条消息。",true);return;
    }
    waitingTurns.removeAt(index);
    restoreOutgoing();
}
void reserveWaitingTask(const QJsonObject &params){
    const auto key=draftKey();
    auto job=currentTurn();
    job.awaiting=activeClientId;
    rememberPriorPlans(job);
    waitingTurns.append({key,params,job});
    removePendingMessage();
    markOutgoing(key,activeClientId,"slotWait");
    activeTurnId.clear();activeClientId.clear();
    liveContext={};editRequest={};editorEditToken.clear();editOrigin={};
    editCompletedTurn.clear();busy=false;replyPhase=ReplyPhase::Idle;
    setStatus({});updateControls();
}
// A first send can be in the background before the server allocates its ID.
// Migrate the draft and tab descriptor together using its exact client ID.
void bindParkedThread(const QString &client,const QString &id,const QString &name){
    if(client.isEmpty() || id.isEmpty() || backgroundTurns.contains(id))return;
    const auto owner=startingSlots.key(client);
    const auto pending=pendingKey(client);
    if(owner.isEmpty() || !backgroundTurns.contains(pending))return;
    auto state=backgroundTurns.take(pending);
    state.thread=id;state.origin.thread=id;
    backgroundTurns.insert(id,state);
    const auto dest=slotKey(state.document,id);
    startingSlots.remove(owner);startingSlots.insert(dest,client);
    if(tabSelections.contains(owner))tabSelections.insert(dest,tabSelections.take(owner));
    if(state.document==documentKey && owner==draftKey()){
        title=name;bindSendThread(id);
        populatePicker();updateControls();return;
    }
    for(const QString prefix:{"draft/","draftImages/","tabOptions/","queue/","outgoing/"}){
        if(!preferences->contains(prefix+owner))continue;
        auto value=preferences->value(prefix+owner);
        if(prefix=="outgoing/"){
            auto row=QJsonDocument::fromJson(value.toByteArray()).object();
            row.insert("threadId",id);
            value=QJsonDocument(row).toJson(QJsonDocument::Compact);
        }
        preferences->setValue(prefix+dest,value);
        preferences->remove(prefix+owner);
    }
    const auto replace=[&](QList<QJsonObject> &rows){
        for(auto &entry:rows){
            if(slotKey(state.document,descriptorSlot(entry))!=owner)continue;
            entry.insert("id",id);entry.insert("title",name);entry.remove("draftSlot");
        }
    };
    if(state.document==documentKey){
        replace(openTabs);replace(closedTabs);saveConversation();refreshTabs();
    }else{
        const auto key=state.document.isEmpty()?QString("conversation"):"documents/"+state.document;
        for(const QString suffix:{"/tabsV2","/closedTabsV2"}){
            auto rows=readTabs(key+suffix);
            if(rows.isEmpty())continue;
            replace(rows);
            preferences->setValue(key+suffix,encodeTabs(rows));
        }
        auto slot=preferences->value(key+"/draftSlot").toString();
        if(preferences->value(key+"/id").toString().isEmpty() &&
           slotKey(state.document,slot.isEmpty()?QString("new"):slot)==owner){
            preferences->setValue(key+"/id",id);
            preferences->setValue(key+"/title",name);
            preferences->remove(key+"/draftSlot");
        }
    }
    preferences->sync();
}
void pumpTaskSlots(){
    if(slotPumpScheduled || quitting || !ready || waitingTurns.isEmpty() || activeTaskCount()>=maxParallelTasks)return;
    slotPumpScheduled=true;
    QTimer::singleShot(0,this,[this]{
        slotPumpScheduled=false;
        while(ready && !quitting && !waitingTurns.isEmpty() && activeTaskCount()<maxParallelTasks){
            // Another paper may share a thread. Do not submit to a busy writer
            // or let one blocked thread hold up other independent documents.
            int next=-1;
            for(int i=0;i<waitingTurns.size();++i){
                const auto &head=waitingTurns.at(i);
                const auto &id=head.state.thread;
                if(head.key==draftKey() && (loadingHistory || busy || followUpPending || pendingUser))continue;
                if(!id.isEmpty() && (backgroundTurns.contains(id) || writingThreads.contains(id) ||
                   (id==threadId && (busy || otherTurnRunning || pendingUser))))continue;
                next=i;
                break;
            }
            if(next<0)return;
            auto job=waitingTurns.takeAt(next);
            const auto entry=QJsonDocument::fromJson(preferences->value("outgoing/"+job.key).toByteArray()).object();
            if(entry.value("clientMessageId")!=job.state.clientId || entry.value("state")!="slotWait")continue;
            if(job.key==draftKey()){
                if(job.params.contains("questionSource"))
                    job.state.request.insert("questionSource",job.params.value("questionSource"));
                beginTurn(job.state.context,job.state.request,false,true);
            }else{
                markOutgoing(job.key,job.state.clientId,"sending");
                storeBackground(job.state,job.key);
                sendPrepared(job.params,false,{});
                updateControls();
            }
        }
    });
}
