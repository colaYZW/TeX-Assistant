// Included inside SidebarController. Only the transient search bar participates
// in the chat layout. Project and search state are local to the current window.
QHash<QString,QString> projectNames,knownProjectNames;
QFrame *chatSearchBar=nullptr;
QLineEdit *chatFind=nullptr;
QLabel *chatMatches=nullptr;
QToolButton *chatPrevious=nullptr,*chatNext=nullptr;
QPointer<MessageWidget> currentMatch;
QPointer<QTextEdit> highlightedText;
QPointer<QPlainTextEdit> highlightedCode;
QPointer<MessageWidget> questionAnchor;
quint64 searchView=0;
QTimer findTimer;

class HistoryDelegate final : public QStyledItemDelegate {
public:
    enum { Info=Qt::UserRole+1, Subtitle, Activity };
    explicit HistoryDelegate(QObject *parent):QStyledItemDelegate(parent){}
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &)const override{
        return {0,option.fontMetrics.height()*2+16};
    }
    void paint(QPainter *painter,const QStyleOptionViewItem &option,const QModelIndex &index)const override{
        auto panel=option;
        initStyleOption(&panel,index);
        panel.text.clear();
        const auto *style=option.widget?option.widget->style():QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem,&panel,painter,option.widget);
        painter->save();
        painter->setClipRect(option.rect);
        const auto area=option.rect.adjusted(9,5,-9,-5);
        const bool selected=option.state.testFlag(QStyle::State_Selected);
        const auto ink=option.palette.color(selected?QPalette::HighlightedText:QPalette::Text);
        auto title=area;title.setHeight(area.height()/2);
        auto subtitle=area;subtitle.setTop(title.bottom()+1);
        painter->setPen(ink);
        painter->setFont(option.font);
        painter->drawText(title,Qt::AlignVCenter|Qt::AlignLeft,
            option.fontMetrics.elidedText(index.data().toString().simplified(),Qt::ElideRight,title.width()));
        auto hint=option.font;
        hint.setPixelSize(qMax(11,option.fontMetrics.height()-6));
        const QFontMetrics metrics(hint);
        painter->setFont(hint);
        auto muted=ink;muted.setAlpha(selected?235:180);
        painter->setPen(muted);
        const auto time=index.data(Activity).toString();
        painter->drawText(subtitle,Qt::AlignVCenter|Qt::AlignRight,time);
        subtitle.setRight(subtitle.right()-metrics.horizontalAdvance(time)-10);
        painter->drawText(subtitle,Qt::AlignVCenter|Qt::AlignLeft,
            metrics.elidedText(index.data(Subtitle).toString(),Qt::ElideRight,qMax(0,subtitle.width())));
        painter->restore();
    }
};

void rememberProjectNames(const QJsonObject &result){
    projectNames.clear();
    for(const auto &entry:result.value("projects").toArray()){
        const auto project=entry.toObject();
        const auto id=project.value("id").toString(),name=project.value("name").toString();
        if(!id.isEmpty() && !name.isEmpty())projectNames.insert(id,name);
    }
}
QString chatProjectLabel(const QJsonObject &row)const{
    if(!row.contains("projectId"))return "项目未确认";
    const auto id=row.value("projectId").toString();
    if(id.isEmpty())return "未归入项目";
    if(id==newProjectId && !newProjectName.isEmpty())return newProjectName;
    return projectNames.value(id,"项目未确认");
}
void rememberChatProject(const QString &id,const QJsonObject &row){
    if(!row.contains("projectId"))return;
    knownProjectNames.insert(id,chatProjectLabel(row));
    const auto project=row.value("projectId").toString();
    if(project.isEmpty() || projectNames.contains(project))return;
    const auto view=conversationView;
    backend->call("projects",{},[this,id,row,view](const QJsonObject &result,const QString &error){
        if(view!=conversationView || threadId!=id || !error.isEmpty())return;
        rememberProjectNames(result);
        knownProjectNames.insert(id,chatProjectLabel(row));
        populatePicker();
    });
}
void updateHistoryRow(QListWidgetItem *item){
    const auto row=item->data(HistoryDelegate::Info).toJsonObject();
    const auto id=row.value("id").toString();
    QString project=chatProjectLabel(row);
    if(id==threadId){
        knownProjectNames.insert(id,project);
        project.prepend(documentKey.isEmpty()?"当前对话 · ":"当前文稿已关联 · ");
    }
    const auto seconds=row.value("recencyAt").toInteger();
    const auto recent=seconds>0?QDateTime::fromSecsSinceEpoch(seconds).toLocalTime():QDateTime();
    QString time;
    if(recent.isValid()){
        const auto today=QDate::currentDate();
        if(recent.date()==today)time=recent.toString("今天 HH:mm");
        else if(recent.date()==today.addDays(-1))time=recent.toString("昨天 HH:mm");
        else time=recent.toString(recent.date().year()==today.year()?"MM-dd HH:mm":"yyyy-MM-dd");
    }
    item->setData(HistoryDelegate::Subtitle,project);
    item->setData(HistoryDelegate::Activity,time);
    item->setData(Qt::AccessibleTextRole,item->text()+"\n"+project+" "+time);
    QStringList detail{item->text(),project};
    if(recent.isValid())detail.append(recent.toString("yyyy-MM-dd HH:mm"));
    if(!row.value("cwd").toString().isEmpty())detail.append(row.value("cwd").toString());
    item->setToolTip(Qt::convertFromPlainText(detail.join('\n')));
}

class ChatFindKeys final : public QObject {
    SidebarController *panel;
public:
    explicit ChatFindKeys(SidebarController *controller):QObject(controller),panel(controller){}
    bool eventFilter(QObject *target,QEvent *event)override{
        if(event->type()!=QEvent::ShortcutOverride && event->type()!=QEvent::KeyPress)return false;
        const auto widget=qobject_cast<QWidget*>(target);
        if(!widget || widget->window()!=panel->window || !panel->dock->isVisible() ||
           (widget!=panel->dock && !panel->dock->isAncestorOf(widget)) || panel->pages->currentIndex()!=0)return false;
        auto *key=static_cast<QKeyEvent*>(event);
        const bool find=key->matches(QKeySequence::Find);
        const bool open=panel->chatSearchBar && panel->chatSearchBar->isVisible();
        const bool close=open && key->key()==Qt::Key_Escape;
        const bool next=open && (key->key()==Qt::Key_F3 ||
            (widget==panel->chatFind && (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter)));
        if(!find && !close && !next)return false;
        event->accept();
        if(event->type()==QEvent::KeyPress){
            if(find)panel->openChatSearch();
            else if(close){panel->closeChatSearch();panel->composer->setFocus();}
            else panel->findChatMessage(key->modifiers().testFlag(Qt::ShiftModifier)?-1:1);
        }
        return true;
    }
};
ChatFindKeys *chatKeys=nullptr;
void setupChatFindKeys(){
    if(chatKeys)return;
    chatKeys=new ChatFindKeys(this);
    // A second Ctrl+F shortcut on the main window conflicts with TeXstudio's
    // Find action. Intercept only events routed through the dock itself.
    dock->installEventFilter(chatKeys);
    composer->installEventFilter(chatKeys);
    connect(dock,&QDockWidget::visibilityChanged,this,[this](bool visible){
        if(!visible && !quitting)closeChatSearch();
    });
}
void openChatSearch(){
    if(!chatSearchBar){
        auto *chat=scroll->parentWidget();
        chatSearchBar=new QFrame(chat);
        chatSearchBar->setObjectName("codexFindBar");
        auto *row=new QHBoxLayout(chatSearchBar);
        row->setContentsMargins(10,6,8,6);
        row->setSpacing(4);
        chatFind=new QLineEdit(chatSearchBar);
        chatFind->setPlaceholderText("查找已加载的消息");
        chatFind->setAccessibleName("查找当前对话中已加载的消息");
        chatFind->setClearButtonEnabled(true);
        chatFind->setMinimumWidth(0);
        chatFind->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        chatFind->installEventFilter(chatKeys);
        row->addWidget(chatFind,1);
        chatMatches=new QLabel(chatSearchBar);
        row->addWidget(chatMatches);
        const auto button=[this,row](const QString &glyph,const QString &label){
            auto *control=new QToolButton(chatSearchBar);
            control->setText(glyph);control->setToolTip(label);control->setAccessibleName(label);
            control->setAutoRaise(true);control->setFixedSize(25,26);
            row->addWidget(control);
            return control;
        };
        chatPrevious=button("↑","上一条匹配消息（Shift+Enter）");
        chatNext=button("↓","下一条匹配消息（Enter）");
        auto *close=button("×","关闭查找（Esc）");
        connect(chatPrevious,&QToolButton::clicked,this,[this]{findChatMessage(-1);});
        connect(chatNext,&QToolButton::clicked,this,[this]{findChatMessage(1);});
        connect(close,&QToolButton::clicked,this,[this]{closeChatSearch();composer->setFocus();});
        findTimer.setSingleShot(true);
        connect(&findTimer,&QTimer::timeout,this,[this]{findChatMessage(0);});
        connect(chatFind,&QLineEdit::textChanged,this,[this]{findTimer.start(120);});
        static_cast<QVBoxLayout*>(chat->layout())->insertWidget(0,chatSearchBar);
    }
    searchView=conversationView;
    chatSearchBar->show();
    chatFind->setFocus();
    chatFind->selectAll();
    findChatMessage(0);
}
void jumpQuestion(int direction){
    QList<MessageWidget*> questions;
    for(int i=0;i<messageLayout->count();++i){
        auto *message=qobject_cast<MessageWidget*>(messageLayout->itemAt(i)->widget());
        if(message && message->role=="user")questions.append(message);
    }
    if(questions.isEmpty())return;
    auto *bar=scroll->verticalScrollBar();
    const int top=bar->value();
    auto position=[this](MessageWidget *message){return message->mapTo(messageBody,QPoint(0,0)).y()-8;};
    int index=questions.indexOf(questionAnchor.data());
    if(index>=0 && top==qBound(0,position(questionAnchor),bar->maximum()))index+=direction;
    else if(direction<0){
        index=questions.size()-1;
        while(index>0 && position(questions.at(index))>=top-1)--index;
    }else{
        index=0;
        while(index+1<questions.size() && position(questions.at(index))<=top+1)++index;
    }
    questionAnchor=questions.at(qBound(0,index,int(questions.size()-1)));
    stickToBottom=false;
    bar->setValue(position(questionAnchor));
}
void clearChatHighlight(){
    if(highlightedText)highlightedText->setExtraSelections({});
    if(highlightedCode)highlightedCode->setExtraSelections({});
    highlightedText=nullptr;
    highlightedCode=nullptr;
    currentMatch=nullptr;
}
void closeChatSearch(){
    if(!chatSearchBar)return;
    clearChatHighlight();
    chatSearchBar->hide();
    chatFind->clear();
    findTimer.stop();
    diagnostic();
}
template <typename Editor>
bool highlightChatText(Editor *editor,const QString &needle){
    auto found=editor->document()->find(needle);
    if(found.isNull())return false;
    QTextEdit::ExtraSelection hit;
    hit.cursor=found;
    hit.format.setBackground(QColor("#FFE08A"));
    hit.format.setForeground(QColor("#1C2027"));
    editor->setExtraSelections({hit});
    found.setPosition(found.selectionStart());
    const auto rect=editor->cursorRect(found);
    const auto start=editor->viewport()->mapTo(messageBody,rect.center());
    scroll->ensureVisible(0,start.y(),0,qMax(35,scroll->viewport()->height()/3));
    return true;
}
void findChatMessage(int direction){
    findTimer.stop();
    const auto needle=chatFind->text().trimmed();
    QList<MessageWidget*> found;
    if(!needle.isEmpty())for(int i=0;i<messageLayout->count();++i){
        const auto entry=messageLayout->itemAt(i);
        auto *message=qobject_cast<MessageWidget*>(entry->widget());
        if(message && message->displayedText.contains(needle,Qt::CaseInsensitive))found.append(message);
    }
    int index=found.indexOf(currentMatch.data());
    if(!found.isEmpty())index=direction && index>=0?(index+direction+found.size())%found.size():0;
    clearChatHighlight();
    chatPrevious->setEnabled(found.size()>1);
    chatNext->setEnabled(found.size()>1);
    const auto scope=hasOlder()?QString("已加载 "):QString();
    chatMatches->setText(needle.isEmpty()?QString():scope+QString("%1/%2").arg(index+1).arg(found.size()));
    chatMatches->setToolTip("仅查找已加载的消息。可到顶部加载更早的消息。");
    if(!found.isEmpty()){
        currentMatch=found.at(index);
        stickToBottom=false;
        bool marked=false;
        for(auto *text:currentMatch->findChildren<QTextEdit*>()){
            if(!highlightChatText(text,needle))continue;
            highlightedText=text;
            marked=true;
            break;
        }
        if(!marked)for(auto *code:currentMatch->findChildren<QPlainTextEdit*>()){
            if(!highlightChatText(code,needle))continue;
            highlightedCode=code;
            marked=true;
            break;
        }
        if(!marked)scroll->ensureWidgetVisible(currentMatch,0,24);
    }
    diagnostic();
}

void historySearchDiagnostics(QJsonObject &value)const{
    value.insert("findBarOpen",chatSearchBar && chatSearchBar->isVisible());
    value.insert("findSummary",chatMatches?chatMatches->text():QString());
    value.insert("foundTurn",currentMatch?currentMatch->turnId:QString());
    value.insert("highlighted",highlightedText || highlightedCode);
    value.insert("chatTitleTooltip",threadPicker->toolTip());
    value.insert("chatShortTitle",threadPicker->text());
    if(historyList && historyDialog && historyDialog->isVisible()){
        QJsonArray labels;
        for(int i=0;i<historyList->count();++i)labels.append(historyList->item(i)->data(Qt::AccessibleTextRole).toString());
        value.insert("historyLabels",labels);
    }
}
bool historySearchProbe(const QString &op,const QJsonObject &value){
    if(op=="findText" && chatFind)chatFind->setText(value.value("text").toString());
    else if(op=="previousQuestion" || op=="nextQuestion"){
        auto *action=displayMenu->findChild<QAction*>(op=="previousQuestion"?"codexPreviousQuestion":"codexNextQuestion");
        if(action)action->trigger();
    }
    else if(op=="findKey"){
        QWidget *target=value.value("editor").toBool()?currentTeXEditor():
            chatFind && chatFind->isVisible()?static_cast<QWidget*>(chatFind):static_cast<QWidget*>(composer);
        if(!target)return true;
        const auto key=value.value("key").toString();
        const auto code=key=="Escape"?Qt::Key_Escape:key=="Return"?Qt::Key_Return:Qt::Key_F;
        auto mods=code==Qt::Key_F?Qt::KeyboardModifiers(Qt::ControlModifier):Qt::KeyboardModifiers();
        if(value.value("shift").toBool())mods|=Qt::ShiftModifier;
        QKeyEvent overrideEvent(QEvent::ShortcutOverride,code,mods);
        QApplication::sendEvent(target,&overrideEvent);
        if(!value.value("editor").toBool()){
            QKeyEvent press(QEvent::KeyPress,code,mods);
            QApplication::sendEvent(target,&press);
        }
    }else if(op=="historyCapture" && historyDialog)historyDialog->grab().save(value.value("path").toString());
    else return false;
    diagnostic();
    return true;
}
