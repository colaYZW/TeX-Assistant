// A selection is a locator, never the identity of the manuscript. Reuse the
// editor snapshot already captured for this send; don't poll or read disk.
bool sameCaptureDocument(const QJsonObject &expected,const QJsonObject &actual)const{
    const auto file=actual.value("file").toString();
    if(file!=currentFile() || fileKey(file)!=documentKey)return false;
    if(expected.isEmpty())return true;
    return expected.value("file")==actual.value("file") &&
           (!file.isEmpty() || expected.value("title")==actual.value("title"));
}

// QDocumentCursor offsets are UTF-16 columns. Reject columns past the end
// of the line even if the resulting flat offset happens to match another line.
static qsizetype selectionOffsetIn(const QJsonObject &context,const QString &body){
    const auto range=context.value("range").toArray();
    const auto selected=context.value("text").toString();
    if(range.size()!=4 || selected.isEmpty())return -1;
    const auto offset=[&](int index)->qsizetype{
        const auto row=range.at(index).toInt(-1),column=range.at(index+1).toInt(-1);
        if(row<0 || row>body.size() || column<0)return -1;
        qsizetype start=0;
        for(int n=0;n<row;++n){
            const auto end=body.indexOf('\n',start);
            if(end<0)return -1;
            start=end+1;
        }
        const auto end=body.indexOf('\n',start);
        return column<=(end<0?body.size():end)-start?start+column:-1;
    };
    const auto start=offset(0);
    if(start<0 || offset(2)!=start+selected.size() ||
       QStringView(body).mid(start,selected.size())!=selected)return -1;
    return start;
}

void dropStaleSelection(){
    pinnedSelection={};
    selectionDismissed=true;
    selectionFallback=true;
    closeSelectionPreview();
    showSourceState();
    diagnostic();
}

static QString useLatestDocument(QJsonObject &context,bool fallback){
    const auto body=context.value("scope")=="document"?context.value("text").toString():
                                                         context.value("document").toString();
    if(body.isEmpty())return "无法读取当前文稿的完整内容，未使用旧选区。";
    if(body.size()>500000)return "全文超过当前发送上限，请选中要处理的部分。";
    for(const auto field:{"document","range","before","after","unique","editDocument"})context.remove(field);
    context.insert("scope","document");
    context.insert("text",body);
    if(fallback)context.insert("selectionFallback",true);
    return {};
}

void refreshSelectionAfterEdit(const QJsonObject &physical,const QJsonObject &result){
    setSourceState(physical,true);
    if(pinnedSelection.isEmpty())return;
    auto current=physical;
    current.insert("document",result.value("documentAfter"));
    if(!resolveTabSelection(pinnedSelection,current)){
        dropStaleSelection();
        return;
    }
    current.remove("document");
    pinnedSelection=current;
    closeSelectionPreview();
    showSourceState();
}

void refreshQueuedSelection(const QJsonObject &entry,const QJsonObject &snapshot,const QJsonObject &request){
    // Keep this queued request's own selection if it still exists. The
    // physical cursor can now belong to a different tab or a later draft.
    const auto view=conversationView;
    followUpPending=true;
    updateControls();
    requestHost("capture",{{"includeProject",true}},[this,view,entry,snapshot,request](const QJsonObject &value){
        followUpPending=false;
        if(view!=conversationView || followUps.isEmpty() || followUps.first()!=entry){
            updateControls();return;
        }
        auto actual=value.value("context").toObject();
        QString error;
        if(!value.value("ok").toBool())error=value.value("error").toString("读取当前文稿失败。");
        else if(!attachContext || !sameCaptureDocument(snapshot,actual))error="排队消息的文稿附件已变化。";
        else{
            auto saved=snapshot;
            const auto body=saved.value("document").toString(),text=saved.value("text").toString();
            saved.insert("unique",!text.isEmpty() && body.contains(text) && body.indexOf(text)==body.lastIndexOf(text));
            if(snapshot.value("scope")!="selection" || selectionOffsetIn(snapshot,body)<0 ||
               !resolveTabSelection(saved,actual))error=useLatestDocument(actual,true);
        }
        if(!error.isEmpty() || !ready || quitting || queuePaused || busy || otherTurnRunning){
            queuePaused=true;
            saveFollowUps();
            if(!error.isEmpty())setStatus(error+" 待发送消息已保留。",true);
            updateControls();return;
        }
        beginTurn(actual,request,true);
    });
}
