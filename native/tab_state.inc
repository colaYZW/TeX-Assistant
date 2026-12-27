// Persist only lightweight descriptors. There is one rendered chat per window.
QList<QJsonObject> openTabs,closedTabs;
QHash<QString,QJsonObject> tabSelections;
QJsonObject currentTab()const{
    return {{"id",threadId},{"title",title},{"projectId",newProjectId},
            {"projectName",newProjectName},{"projectCwd",newProjectCwd},{"draftSlot",draftSlot}};
}
static QString descriptorSlot(const QJsonObject &tab){
    const auto id=tab.value("id").toString();
    const auto slot=tab.value("draftSlot").toString();
    return !id.isEmpty()?id:slot.isEmpty()?QString("new"):slot;
}
static QString slotKey(const QString &document,const QString &slot){
    return document.isEmpty()?slot:document+"-"+slot;
}
static QJsonObject freshTab(QJsonObject entry={}){
    entry.insert("id",QString());
    entry.insert("draftSlot","new-"+QUuid::createUuid().toString(QUuid::Id128));
    return entry;
}
void setCurrentTab(const QJsonObject &tab){
    threadId=tab.value("id").toString();
    title=tab.value("title").toString();
    draftSlot=tab.value("draftSlot").toString();
    newProjectId=tab.value("projectId").toString();
    newProjectName=tab.value("projectName").toString();
    newProjectCwd=tab.value("projectCwd").toString();
}
int tabCount()const{return qMax(1,int(openTabs.size()));}
QJsonObject tabAt(int index)const{return index==activeTab?currentTab():openTabs.value(index);}
int tabIndex(const QString &id)const{
    if(id==threadId)return activeTab;
    if(!id.isEmpty())for(int i=0;i<openTabs.size();++i)
        if(i!=activeTab && openTabs[i].value("id").toString()==id)return i;
    return -1;
}
static QByteArray encodeTabs(const QList<QJsonObject> &tabs){
    QJsonArray rows;
    for(const auto &tab:tabs)rows.append(tab);
    return QJsonDocument(rows).toJson(QJsonDocument::Compact);
}
QList<QJsonObject> readTabs(const QString &key)const{
    QList<QJsonObject> rows;
    QSet<QString> seen;
    const auto entries=QJsonDocument::fromJson(preferences->value(key).toByteArray()).array();
    for(const auto &value:entries){
        if(!value.isObject())continue;
        auto row=value.toObject();
        const auto slot=descriptorSlot(row);
        if(seen.contains(slot))continue;
        seen.insert(slot);rows.append(row);
    }
    return rows;
}
void persistTabs(const QString &key){
    if(openTabs.isEmpty()){openTabs.append(currentTab());activeTab=0;}
    openTabs[activeTab]=currentTab();
    preferences->setValue(key+"/activeTab",activeTab);
    preferences->setValue(key+"/tabsV2",encodeTabs(openTabs));
    if(closedTabs.isEmpty())preferences->remove(key+"/closedTabsV2");
    else preferences->setValue(key+"/closedTabsV2",encodeTabs(closedTabs));
    preferences->remove(key+"/companion");
}
QString tabState(const QJsonObject &tab,bool current)const{
    const auto id=tab.value("id").toString();
    const auto key=slotKey(documentKey,descriptorSlot(tab));
    if(isWaitingSlot(key))return "queued";
    if(!id.isEmpty() && hasQuestion(id,documentKey))return "waiting";
    if((current && (busy || otherTurnRunning || pendingUser)) ||
       (!id.isEmpty() && (backgroundTurns.contains(id) || writingThreads.contains(id))) ||
       startingSlots.contains(key))return "running";
    return id.isEmpty()?QString("idle"):tabResults.value(documentKey+"/"+id,"idle");
}
QString tabTitle(const QJsonObject &tab)const{
    const auto id=tab.value("id").toString();
    if(!id.isEmpty())return tab.value("title").toString().isEmpty()?QString("当前对话"):tab.value("title").toString();
    const auto project=tab.value("projectName").toString();
    return project.isEmpty()?QString("新对话"):QString("新对话 · ")+project;
}
void refreshTabs(){
    QList<ConversationTabs::Entry> entries;
    const int count=tabCount();
    for(int i=0;i<count;++i){
        const auto data=tabAt(i);
        const auto id=data.value("id").toString();
        const auto project=knownProjectNames.value(id);
        auto name=tabTitle(data);
        if(count>1 && id.isEmpty() && name=="新对话")name+=" "+QString::number(i+1);
        auto tooltip=name+(project.isEmpty() || id.isEmpty()?QString():"\n项目 · "+project);
        const auto state=tabState(data,i==activeTab);
        if(state=="running")tooltip+="\n关闭标签后仍在后台运行";
        if(state=="queued")tooltip+="\n等待任务名额，关闭标签不会取消";
        entries.append({name,state,tooltip,true});
    }
    threadPicker->setTabs(entries,activeTab,window->palette().color(QPalette::Window).lightness()<128);
}
void tabDiagnostic(QJsonObject &value)const{
    QJsonArray ids;QJsonObject states;
    int visible=0;bool fits=true;
    for(int i=0;i<tabCount();++i){
        const auto row=tabAt(i);
        const auto id=row.value("id").toString();
        ids.append(id);
        states.insert(id.isEmpty()?descriptorSlot(row):id,tabState(row,i==activeTab));
        auto *button=threadPicker->findChild<QPushButton*>("codexConversationTab"+QString::number(i));
        if(button && !button->isHidden()){
            ++visible;
            fits=fits && button->width()>=56 && threadPicker->rect().contains(button->geometry());
        }
    }
    value.insert("tabCount",tabCount());
    value.insert("tabIds",ids);value.insert("visibleTabCount",visible);
    value.insert("activeTab",activeTab);value.insert("tabStates",states);
    value.insert("tabBarFits",fits && visible>0);
    value.insert("activeTaskCount",activeTaskCount());
    value.insert("waitingTaskCount",int(waitingTurns.size()));
    value.insert("waitingMessageVisible",waitingBubble && !waitingBubble->isHidden());
}
void saveTabSettings(){
    const QJsonObject values{{"model",modelId},{"name",modelName},{"effort",effortId},
                             {"tier",serviceTier},{"attach",attachContext}};
    preferences->setValue("tabOptions/"+draftKey(),QJsonDocument(values).toJson(QJsonDocument::Compact));
}
void loadTabSettings(){
    const auto settings=QJsonDocument::fromJson(preferences->value("tabOptions/"+draftKey()).toByteArray()).object();
    const auto legacy=[this](const QString &key){return preferences->value("composer/"+key).toString();};
    modelId=settings.value("model").toString(legacy("model"));
    modelName=settings.value("name").toString(legacy("modelName"));
    effortId=settings.value("effort").toString(legacy("effort"));
    const auto tier=legacy("serviceTier");
    serviceTier=settings.value("tier").toString(preferences->value("composer/speedOverride",tier=="default"?QString():tier).toString());
    attachContext=settings.value("attach").toBool(preferences->value("context/enabled",true).toBool());
}
void loadTabBinding(){
    const auto key=bindingKey();
    draftSlot=preferences->value(key+"/draftSlot").toString();
    openTabs=readTabs(key+"/tabsV2");
    closedTabs=readTabs(key+"/closedTabsV2");
    const int index=preferences->value(key+"/activeTab",0).toInt();
    if(openTabs.isEmpty()){
        // The original two-tab format stored the selected tab in the document binding.
        const auto other=QJsonDocument::fromJson(preferences->value(key+"/companion").toByteArray()).object();
        openTabs.append(currentTab());activeTab=0;
        if(!other.isEmpty() && descriptorSlot(other)!=threadKey()){
            if(index==1){openTabs.prepend(other);activeTab=1;}
            else openTabs.append(other);
        }
    }else{
        activeTab=qBound(0,index,int(openTabs.size())-1);
        setCurrentTab(openTabs.at(activeTab));
    }
    pinnedSelection={};selectionFallback=false;
    loadTabSettings();
}
// A tab-local selection is just the selected text and a small amount of context.
// Never persist a manuscript snapshot, move the physical cursor or send an unverified range.
static bool resolveTabSelection(const QJsonObject &saved,QJsonObject &actual){
    const auto body=actual.value("document").toString();
    const auto text=saved.value("text").toString();
    if(text.isEmpty() || body.isEmpty() || actual.value("file")!=saved.value("file"))return false;
    auto at=body.indexOf(text);
    if(at<0)return false;
    if(!saved.value("unique").toBool() || at!=body.lastIndexOf(text)){
        const auto left=saved.value("before").toString();
        const auto anchor=left+text+saved.value("after").toString();
        at=body.indexOf(anchor);
        if(at<0 || at!=body.lastIndexOf(anchor))return false;
        at+=left.size();
    }
    const auto end=at+text.size();
    const auto line=QStringView(body).left(at).count('\n');
    const auto col=[&body](qsizetype n){return n?n-body.lastIndexOf('\n',n-1)-1:0;};
    actual.insert("scope","selection");
    actual.insert("unique",body.indexOf(text)==body.lastIndexOf(text));
    actual.insert("text",text);
    actual.insert("range",QJsonArray{qint64(line),qint64(col(at)),qint64(line+text.count('\n')),qint64(col(end))});
    actual.insert("before",body.mid(qMax<qsizetype>(0,at-64),qMin<qsizetype>(64,at)));
    actual.insert("after",body.mid(end,64));
    return true;
}
void forgetClosed(const QString &slot){
    closedTabs.removeIf([&](const QJsonObject &tab){return descriptorSlot(tab)==slot;});
}
void rememberClosed(const QJsonObject &tab){
    const auto slot=descriptorSlot(tab);
    forgetClosed(slot);
    closedTabs.prepend(tab);
    // Named chats remain available through history. Never orphan a local
    // unsent draft, an unconfirmed send, a queued submission or a live chat.
    for(int i=int(closedTabs.size())-1;i>=24;--i){
        const auto item=closedTabs[i];
        const auto id=item.value("id").toString();
        const auto key=slotKey(documentKey,descriptorSlot(item));
        const auto state=tabState(item,false);
        if(state=="running" || state=="queued" || state=="waiting" || preferences->contains("outgoing/"+key) ||
           preferences->contains("queue/"+key) || (id.isEmpty() &&
            (!preferences->value("draft/"+key).toString().isEmpty() || preferences->contains("draftImages/"+key))))continue;
        tabSelections.remove(key);closedTabs.removeAt(i);
    }
}
void changeTab(QJsonObject next,int index,bool closeCurrent=false,bool unlink=false){
    if(!documentViewCanSwitch() || fileKey(currentFile())!=documentKey)return;
    const auto old=currentTab();
    const auto selected=attachedSourceState().value("scope")=="selection";
    const auto saved=tabSelections.value(slotKey(documentKey,descriptorSlot(next)));
    auto switchView=[this,next,index,closeCurrent,unlink,old,selected,saved,view=conversationView](const QJsonObject &result){
        if(view!=conversationView || !documentViewCanSwitch() || fileKey(currentFile())!=documentKey)return;
        auto physical=result.value("context").toObject();
        if(!result.isEmpty() && (!result.value("ok").toBool() || fileKey(physical.value("file").toString())!=documentKey)){
            setStatus("无法核对当前文稿的选区，请稍后再切换。",true);return;
        }
        auto outgoingSelection=pinnedSelection;
        if(selected && outgoingSelection.isEmpty() && physical.value("scope")=="selection"){
            const auto body=physical.value("document").toString(),text=physical.value("text").toString();
            outgoingSelection=physical;
            outgoingSelection.insert("unique",!body.isEmpty() && body.indexOf(text)==body.lastIndexOf(text));
            outgoingSelection.remove("document");
        }
        if(outgoingSelection.isEmpty())tabSelections.remove(draftKey());
        else tabSelections.insert(draftKey(),outgoingSelection);
        saveDraft();saveTabSettings();
        parkTurn();
        if(openTabs.isEmpty())openTabs.append(old);
        openTabs[activeTab]=old;
        int target=index;
        if(closeCurrent){
            if(!unlink)rememberClosed(old);
            else tabSelections.remove(draftKey());
            openTabs.removeAt(activeTab);
            if(target>activeTab)--target;
        }
        if(target<0){
            target=int(openTabs.size());
            openTabs.append(next);
        }
        activeTab=target;
        forgetClosed(descriptorSlot(next));
        setCurrentTab(next);
        loadTabSettings();
        closeSelectionPreview();
        if(!physical.isEmpty())setSourceState(physical);
        pinnedSelection={};selectionFallback=false;
        if(attachContext && !saved.isEmpty()){
            if(resolveTabSelection(saved,physical)){
                physical.remove("document");pinnedSelection=physical;
            }else selectionFallback=true;
        }
        selectionDismissed=pinnedSelection.isEmpty();
        saveConversation();
        resetConversationView();
        showSourceState();
        if(attachContext && sourceState.isEmpty())queueSourceRefresh();
    };
    if(!saved.isEmpty() || (selected && pinnedSelection.isEmpty()))requestHost("capture",{},switchView);
    else switchView({});
}
void activateTab(int index){
    if(index>=0 && index<openTabs.size() && index!=activeTab)changeTab(openTabs.at(index),index);
}
bool emptyPlaceholder()const{
    return threadId.isEmpty() && newProjectId.isEmpty() && !hasDraft() && !busy &&
           !pendingUser && outgoing.isEmpty() && followUps.isEmpty() && !isWaitingSlot(draftKey());
}
void closeTab(int index){
    if(index<0 || index>=openTabs.size() || !documentViewCanSwitch() || fileKey(currentFile())!=documentKey)return;
    if(index==activeTab){
        const int target=openTabs.size()==1?-1:index+1<openTabs.size()?index+1:index-1;
        changeTab(target<0?freshTab():tabAt(target),target,true);
        return;
    }
    const auto closing=openTabs.takeAt(index);
    if(index<activeTab)--activeTab;
    rememberClosed(closing);
    saveConversation();refreshTabs();diagnostic();
}
void reopenTab(){
    if(closedTabs.isEmpty()){setStatus("当前文稿没有最近关闭的标签。");return;}
    const auto next=closedTabs.front();
    changeTab(next,-1,openTabs.size()==1 && emptyPlaceholder(),true);
}
void openTab(QJsonObject next,bool unlink=false){
    if(!documentViewCanSwitch() || fileKey(currentFile())!=documentKey)return;
    const auto id=next.value("id").toString();
    if(!id.isEmpty()){
        const int match=tabIndex(id);
        if(match>=0){activateTab(match);return;}
    }
    if(unlink && (busy || !outgoing.isEmpty() || !followUps.isEmpty() || hasQuestion(threadId,documentKey) ||
                  writingThreads.contains(threadId) || (threadId.isEmpty() && hasDraft()))){
        setStatus("请先完成当前任务或保存草稿，再解除关联。");return;
    }
    if(id.isEmpty())next=freshTab(next);
    // Loading a named conversation may reuse the untouched landing page.
    // The explicit + action always opens a distinct draft, even if it is blank.
    const bool replace=unlink || (!id.isEmpty() && emptyPlaceholder());
    changeTab(next,-1,replace,replace);
}
