// One window for the selected conversation. Keep unloaded turns as data,
// not as editors, text documents, receipt controls and rendered math.
static constexpr int historyPageSize=12;
struct HistoryTurn {
    QString id;
    QJsonArray rows;
    QByteArray packed;
    bool hasPlan=false;
    QJsonArray items()const{
        if(packed.isEmpty())return rows;
        return QJsonDocument::fromJson(qUncompress(packed)).array();
    }
};
QList<HistoryTurn> earlierTurns,shownTurns;
bool expandedHistory=false;
int bufferedMessages=0;

static QList<HistoryTurn> historyGroups(const QJsonArray &messages){
    QList<HistoryTurn> groups;
    for(const auto &v:messages){
        const auto item=v.toObject();
        const auto id=item.value("turnId").toString();
        if(groups.isEmpty() || groups.last().id!=id || id.isEmpty())
            groups.append(HistoryTurn{id,{}});
        groups.last().rows.append(item);
    }
    return groups;
}
bool hasOlder()const{return !earlierTurns.isEmpty() || !historyCursor.isEmpty();}
void updateOlderButton(){
    olderButton->setVisible(hasOlder());
    olderButton->setEnabled(!loadingHistory);
}
void resetHistoryWindow(){
    earlierTurns.clear();shownTurns.clear();
    bufferedMessages=0;expandedHistory=false;
}
void archiveTurn(HistoryTurn group){
    bufferedMessages+=int(group.rows.size());
    qsizetype chars=0;
    for(const auto &row:std::as_const(group.rows)){
        const auto entry=row.toObject();
        const auto text=entry.value("text").toString();
        chars+=text.size();
        if(entry.value("role")=="assistant" && entry.value("phase")!="commentary" &&
           (editBlockOffset(text)>=0 || text.trimmed().startsWith('{'))){
            group.hasPlan=true;
            // Keeping a receipt off screen must not postpone tracking a manual
            // save or the recovery of a mixed document/project transaction.
            const auto key=receiptKey(threadId,group.id,text);
            auto receipt=readEditReceipt(key);
            if(receipt.contains("projectReceipt") ||
               (receipt.isEmpty() && preferences->contains(stageKey(key)))){
                receipt=inspectProjectReceipt(key,receipt);
                watchMixedSource(receipt.value("file").toString());
            }
            trackEditSave(key,receipt,true);
        }
    }
    // A single response can contain several large project files. Keep no
    // rendered document or redundant UTF-16 copy for old pages.
    if(chars>4096){
        group.packed=qCompress(QJsonDocument(group.rows).toJson(QJsonDocument::Compact),1);
        if(!group.packed.isEmpty())group.rows={};
    }
    earlierTurns.append(std::move(group));
}
// Replay checks must also see plans whose widgets have not been constructed.
// Do not restore, arm or apply edits as a side effect of loading an old page.
bool matchBufferedPlan(const QJsonObject &plan,const QString &text,const QString &request,
                       QSet<QByteArray> *collect=nullptr)const{
    const auto token=plan.value("token").toString();
    for(const auto &group:earlierTurns)if(group.hasPlan)for(const auto &row:group.items()){
        const auto entry=row.toObject();
        if(entry.value("role")!="assistant" || entry.value("phase")=="commentary")continue;
        const auto old=entry.value("text").toString();
        if(collect){
            if(editBlockOffset(old)<0)continue;
            const auto candidate=texstudioEdit(old);
            if(!candidate.value("token").toString().isEmpty()){
                collect->insert(planSignature(candidate));continue;
            }
        }else if(!token.isEmpty()){
            if(old.contains(token) && planSignature(texstudioEdit(old))==planSignature(plan))return true;
            continue;
        }else if(old!=text)continue;
        const auto saved=readEditReceipt(receiptKey(threadId,group.id,old));
        if(!saved.isEmpty() && saved.value("requestHash").toString()!=request){
            if(!collect)return true;
            collect->insert(QCryptographicHash::hash(old.toUtf8(),QCryptographicHash::Sha256));
        }
    }
    return false;
}
void loadBufferedHistory(){
    if(earlierTurns.isEmpty())return;
    const auto view=conversationView;
    auto *bar=scroll->verticalScrollBar();
    const int top=bar->value(),maximum=bar->maximum();
    expandedHistory=true;stickToBottom=false;preservingHistoryScroll=true;
    for(int i=0;i<historyPageSize && !earlierTurns.isEmpty();++i){
        auto group=earlierTurns.takeLast();
        if(!group.packed.isEmpty()){
            group.rows=group.items();
            group.packed.clear();
        }
        bufferedMessages-=int(group.rows.size());
        for(auto it=group.rows.constEnd();it!=group.rows.constBegin();){
            --it;mergeHistoryMessage((*it).toObject(),true);
        }
        shownTurns.prepend(std::move(group));
    }
    updateOlderButton();
    QTimer::singleShot(0,this,[this,view,top,maximum]{
        if(view!=conversationView)return;
        auto *bar=scroll->verticalScrollBar();
        bar->setValue(top+qMax(0,bar->maximum()-maximum));
        preservingHistoryScroll=false;updateJumpLatest();
    });
    if(chatFind && !chatFind->text().isEmpty())findTimer.start(0);
    diagnostic();
}
void appendHistory(const QJsonArray &messages,bool firstPage){
    const auto groups=historyGroups(messages);
    int first=0;
    if(firstPage){
        first=qMax(0,int(groups.size())-historyPageSize);
        for(int i=0;i<first;++i)archiveTurn(groups[i]);
    }
    QSet<QString> hidden;
    if(!firstPage)for(const auto &g:std::as_const(earlierTurns))hidden.insert(g.id);
    for(int i=first;i<groups.size();++i){
        const auto &group=groups[i];
        if(!group.id.isEmpty() && hidden.contains(group.id))continue;
        auto match=std::find_if(shownTurns.begin(),shownTurns.end(),[&](const HistoryTurn &g){
            return !group.id.isEmpty() && group.id==g.id;
        });
        if(match==shownTurns.end())shownTurns.append(group);
        else if(match->rows==group.rows)continue;
        else *match=group;
        for(const auto &row:group.rows)mergeHistoryMessage(row.toObject(),false);
    }
    trimHistoryWindow();
    updateOlderButton();
}
void catchUpAfterTurn(){
    // During a run of short turns the usual poll can always fall while busy.
    // Reconcile only when the active view has grown past a page. A streamed
    // message is retired only after the original history has identified it.
    if(messageItems.size()<=historyPageSize*2 || expandedHistory || !stickToBottom)return;
    QTimer::singleShot(0,this,[this,view=conversationView]{
        if(view!=conversationView || quitting || busy || pendingUser)return;
        trimHistoryWindow();updateOlderButton();
        if(messageItems.size()>historyPageSize*2)refreshHistory();
    });
}
void trimHistoryWindow(){
    // Do not disturb a reader, a pending send, a preview or unconfirmed text.
    if(expandedHistory || !stickToBottom || busy || pendingUser || !outgoing.isEmpty() ||
       pages->currentIndex()!=0 || (chatSearchBar && !chatSearchBar->isHidden()))return;
    while(shownTurns.size()>historyPageSize){
        const auto &old=shownTurns.constFirst();
        if(old.id.isEmpty())break;
        QList<MessageWidget*> release;
        for(auto *message:std::as_const(messageItems)){
            if(message->turnId!=old.id)continue;
            if(!message->final || message->awaitingHistoryId)return;
            if(!message->reviewEdits.isEmpty() && !pendingPreviews.contains(editResultKey(message)))return;
            release.append(message);
        }
        if(auto *activity=turnActivities.take(old.id))delete activity;
        for(auto *message:release){
            messageItems.remove(message->itemId);
            if(message->role=="assistant")visibleReceipts.remove(editResultKey(message));
            delete message;
        }
        archiveTurn(shownTurns.takeFirst());
    }
}
void historyDiagnostic(QJsonObject &value)const{
    value.insert("bufferedMessages",bufferedMessages);
    value.insert("hasOlder",hasOlder());
    QJsonArray ids;
    for(int i=2;i<messageLayout->count()-1;++i)
        if(auto *m=qobject_cast<MessageWidget*>(messageLayout->itemAt(i)->widget()))ids.append(m->itemId);
    value.insert("messageIds",ids);
}
