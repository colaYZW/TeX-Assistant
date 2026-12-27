// Included by SidebarController. The normal composer (including its attachment
// and draft state) is never used as temporary storage for an input request.
struct InputForm {
    QString id,thread,turn,document,item,mode,problem;
    QJsonArray questions;
    int index=0;
    bool sending=false,ended=false,uncertain=false,blocked=false;
    QHash<int,int> choices;
    QHash<int,QString> typed;
    QJsonObject question()const{return questions.at(index).toObject();}
    QString answer(int at)const{
        const auto selected=choices.value(at,-1);
        if(selected<0)return typed.value(at);
        return questions.at(at).toObject().value("options").toArray().at(selected).toObject().value("label").toString();
    }
};
using InputPtr=QSharedPointer<InputForm>;
QList<InputPtr> inputForms;
QSet<QString> closedForms;
QFrame *questionCard=nullptr;
QLabel *questionHeading,*questionNote,*questionTitle;
QScrollArea *questionScroll;
QVBoxLayout *questionList;
QLineEdit *questionInput;
QPushButton *questionBack,*questionSkip,*questionNext;
QList<QPushButton*> questionOptions;
QString renderedQuestion;
int renderedPage=-1;

InputPtr currentForm()const{
    for(const auto &f:inputForms)if(f->thread==threadId && f->document==documentKey)return f;
    return {};
}
bool hasQuestion(const QString &id,const QString &file)const{
    for(const auto &f:inputForms)if(f->thread==id && f->document==file)return true;
    return false;
}
void forgetQuestions(const QString &id){
    inputForms.removeIf([&](const InputPtr &f){return f->thread==id;});
}
static void removeAnsweredItems(InputForm &form,const QSet<QString> &ids){
    for(int i=int(form.questions.size())-1;i>=0;--i){
        if(!ids.contains(form.questions.at(i).toObject().value("id").toString()))continue;
        form.questions.removeAt(i);
        for(int j=i;j<form.questions.size();++j){
            form.choices[j]=form.choices.value(j+1,-1);
            form.typed[j]=form.typed.value(j+1);
        }
        form.choices.remove(int(form.questions.size()));form.typed.remove(int(form.questions.size()));
        if(form.index>i || form.index==form.questions.size())form.index=qMax(0,form.index-1);
    }
}
void clearInputRequests(){
    inputForms.clear();
    syncQuestionCard();
}
void dismissQuestion(const InputPtr &f){
    if(closedForms.size()>=256)closedForms.clear();
    closedForms.insert(f->id);
    inputForms.removeAll(f);
    updateControls();
}
static QString formKey(const QString &thread,const QString &turn,const QString &item){
    return "item-"+editorHash(thread+"/"+turn+"/"+item);
}
void acceptQuestion(const QJsonObject &packet,const QString &thread,const QString &turn,
                    const QString &document,bool ended=false){
    const auto item=packet.value("itemId").toString();
    const auto mode=packet.value("mode").toString("rpc");
    const auto id=mode=="rpc"?packet.value("requestId").toString():formKey(thread,turn,item);
    const auto questions=packet.value("questions").toArray();
    if(id.isEmpty() || thread.isEmpty() || turn.isEmpty() || item.isEmpty() || questions.isEmpty() ||
       closedForms.contains(id) || (mode!="rpc" && mode!="async" && mode!="next"))return;
    for(const auto &old:inputForms){
        if(old->id==id || (old->thread==thread && old->turn==turn && old->item==item)){
            if(old->thread!=thread || old->turn!=turn || old->item!=item)return;
            if(old->mode=="async" && questions.size()<old->questions.size()){
                QSet<QString> removed;
                for(const auto &q:old->questions)removed.insert(q.toObject().value("id").toString());
                for(const auto &q:questions)removed.remove(q.toObject().value("id").toString());
                if(!removed.isEmpty() && removed.size()<old->questions.size()){
                    removeAnsweredItems(*old,removed);
                    renderedPage=-1;
                }
            }
            if(ended && old->mode!="rpc")old->ended=true;
            return;
        }
    }
    auto f=InputPtr::create();
    f->thread=thread;f->turn=turn;f->document=document;f->item=item;
    f->id=id;f->questions=questions;f->mode=mode;f->ended=ended;
    inputForms.append(f);
}
void syncHistoryQuestions(const QJsonObject &history){
    if(!history.contains("openQuestions") || history.value("threadId")!=threadId)return;
    const auto turn=history.value("latestTurn").toString();
    const bool ended=history.value("latestTurnStatus")=="completed";
    if(turn.isEmpty() || (busy && controlledTurn()!=turn) || backgroundTurns.contains(threadId))return;
    QSet<QString> live;
    for(const auto &entry:history.value("openQuestions").toArray()){
        const auto packet=entry.toObject();
        live.insert(formKey(threadId,turn,packet.value("itemId").toString()));
        acceptQuestion(packet,threadId,turn,documentKey,ended);
    }
    inputForms.removeIf([&](const InputPtr &f){
        return f->thread==threadId && f->mode!="rpc" && !f->sending &&
               !live.contains(f->id) && (!busy || f->turn!=turn);
    });
}
bool handleQuestionEvent(const QString &kind,const QString &id,const QJsonObject &event){
    const auto turn=event.value("turnId").toString();
    if(kind=="userInputResolved" || kind=="questionAnswered"){
        const auto answers=event.value("answeredIds").toArray();
        const auto forms=inputForms;
        for(const auto &f:forms){
            if(f->thread!=id || f->turn!=turn)continue;
            if(kind=="userInputResolved"){
                if(f->mode!="rpc" || f->id!=event.value("requestId"))continue;
            }else{
                if(f->mode!="async")continue;
                QSet<QString> ids;
                for(const auto &q:answers)ids.insert(q.toString());
                const auto prior=f->questions.size();
                removeAnsweredItems(*f,ids);
                if(!f->questions.isEmpty()){
                    if(prior!=f->questions.size()){renderedPage=-1;updateControls();}
                    continue;
                }
            }
            if(event.value("reason")=="disconnected" && f->thread==threadId && f->sending)
                setStatus("连接已断开，无法确认回答是否送达。请先核对原对话。",true);
            dismissQuestion(f);
        }
        return true;
    }
    if(kind=="completed"){
        const bool success=event.value("status")=="completed" && !event.value("recoveryNeeded").toBool();
        inputForms.removeIf([&](const InputPtr &f){
            if(f->thread!=id || f->turn!=turn)return false;
            f->ended=true;f->blocked=false;
            if(!f->uncertain)f->problem.clear();
            return !success || f->mode=="rpc";
        });
        return false;
    }
    const bool rpc=kind=="userInputRequested";
    if(!rpc && (kind!="message" || !event.contains("question")))return false;
    const auto parked=backgroundTurns.constFind(id);
    if(parked!=backgroundTurns.constEnd() && parked->turn==turn && !parked->cancelled){
        acceptQuestion(rpc?event:event.value("question").toObject(),id,turn,parked->document);
    }else if(threadId==id && !cancelRequested && (busy || pendingUser) &&
             (turn==activeTurnId || (pendingUser && (outgoing.value("turnId")==turn || editOrigin.turn==turn)))){
        acceptQuestion(rpc?event:event.value("question").toObject(),id,turn,documentKey);
    }
    updateControls();
    return rpc;
}

void styleQuestionCard(bool dark){
    if(!questionCard)return;
    questionCard->setStyleSheet(QString::fromUtf8(R"css(
        QFrame#inputCard { background:%1; border:1px solid %2; border-radius:13px; }
        QFrame#inputCard QLabel { background:transparent; color:%3; border:0; font-size:14px; }
        QFrame#inputCard QLabel#questionHeading { color:%4; font-size:12px; font-weight:600; }
        QFrame#inputCard QLabel#questionTitle { font-size:15px; font-weight:600; }
        QFrame#inputCard QLabel#questionNote { font-size:12px; color:%5; }
        QFrame#inputCard QPushButton { background:transparent; color:%4; border:1px solid transparent; padding:4px 8px; border-radius:7px; font-size:13px; }
        QFrame#inputCard QPushButton:hover { background:%6; }
        QFrame#inputCard QPushButton#option { background:%1; border:1px solid %2; padding:0; }
        QFrame#inputCard QPushButton#option:hover, QFrame#inputCard QPushButton#option:checked { background:%6; border-color:%4; }
        QFrame#inputCard QLabel#optionText { color:%3; font-weight:400; }
        QFrame#inputCard QLabel#optionChosen { color:%4; font-weight:600; }
        QFrame#inputCard QPushButton#reply { background:#2859B5; color:white; }
        QFrame#inputCard QPushButton#reply:disabled { background:%6; color:%5; }
        QFrame#inputCard QLineEdit { background:%1; color:%3; padding:6px; border:1px solid %2; border-radius:7px; font-size:14px; }
        QFrame#inputCard QLineEdit:focus, QFrame#inputCard QPushButton:focus { border:1px solid %4; }
        QFrame#inputCard QScrollArea, QWidget#questionContents { background:transparent; border:0; }
    )css").arg(dark?"#1C2027":"#FFFFFF",dark?"#454F5F":"#DDE3EC",dark?"#EAF0F8":"#1B1B1B",
               dark?"#99BBFF":"#255CB5",dark?"#BAC5D5":"#5B687D",dark?"#293B59":"#EBF2FF"));
}
void buildQuestionCard(){
    questionCard=new QFrame(composerBottom);
    questionCard->setObjectName("inputCard");
    questionCard->hide();
    questionCard->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    auto *box=new QVBoxLayout(questionCard);
    box->setContentsMargins(11,7,11,10);box->setSpacing(6);
    auto *header=new QHBoxLayout();header->setSpacing(5);
    questionHeading=new QLabel(questionCard);questionHeading->setObjectName("questionHeading");
    questionSkip=new QPushButton("跳过",questionCard);
    header->addWidget(questionHeading,1);header->addWidget(questionSkip);
    box->addLayout(header);
    questionScroll=new QScrollArea(questionCard);
    questionScroll->setFrameShape(QFrame::NoFrame);
    questionScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    questionScroll->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    questionScroll->setWidgetResizable(true);
    auto *contents=new QWidget(questionScroll);contents->setObjectName("questionContents");
    questionList=new QVBoxLayout(contents);questionList->setSpacing(5);questionList->setContentsMargins(0,0,0,0);
    questionList->setAlignment(Qt::AlignTop);
    questionTitle=new QLabel(contents);
    questionTitle->setObjectName("questionTitle");questionTitle->setTextFormat(Qt::PlainText);
    questionTitle->setWordWrap(true);questionTitle->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    questionList->addWidget(questionTitle);
    questionScroll->setWidget(contents);contents->setAutoFillBackground(false);
    box->addWidget(questionScroll);
    questionInput=new QLineEdit(questionCard);questionInput->setAccessibleName("填写回答");
    questionInput->setMaxLength(16384);questionInput->setMinimumWidth(0);
    box->addWidget(questionInput);
    questionNote=new QLabel(questionCard);questionNote->setWordWrap(true);questionNote->setTextFormat(Qt::PlainText);
    questionNote->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);questionNote->setObjectName("questionNote");
    box->addWidget(questionNote);
    auto *actions=new QHBoxLayout();actions->setSpacing(4);
    questionBack=new QPushButton("上一题",questionCard);
    questionNext=new QPushButton("提交回答",questionCard);questionNext->setObjectName("reply");
    actions->addWidget(questionBack);actions->addStretch();actions->addWidget(questionNext);
    box->addLayout(actions);
    connect(questionBack,&QPushButton::clicked,this,[this]{
        if(auto f=currentForm();f && f->index>0 && !f->sending){--f->index;syncQuestionCard();diagnostic();}
    });
    connect(questionSkip,&QPushButton::clicked,this,[this]{submitQuestion(true);});
    connect(questionNext,&QPushButton::clicked,this,[this]{submitQuestion(false);});
    connect(questionInput,&QLineEdit::returnPressed,questionNext,&QPushButton::click);
    connect(questionInput,&QLineEdit::textChanged,this,[this](const QString &value){
        if(auto f=currentForm();f && !f->sending){
            f->typed[f->index]=value;f->choices.remove(f->index);
            syncQuestionButtons(f);diagnostic();
        }
    });
}
void selectQuestionOption(int index){
    const auto f=currentForm();
    if(!f || f->sending || index<0 || index>=questionOptions.size())return;
    f->choices.insert(f->index,index);f->typed.remove(f->index);
    QSignalBlocker guard(questionInput);questionInput->clear();
    syncQuestionButtons(f);diagnostic();
}
void fitQuestionCard(){
    if(!questionCard || questionCard->isHidden())return;
    const int w=qMax(180,qMin(790,dock->width())-64);
    int height=questionTitle->heightForWidth(w)+4;
    for(auto *option:std::as_const(questionOptions)){
        auto *label=option->findChild<QLabel*>();
        const int h=qMax(34,label->heightForWidth(w-24)+14);
        option->setFixedHeight(h);
        height+=h+questionList->spacing();
    }
    questionList->parentWidget()->setMinimumHeight(height);
    questionScroll->setFixedHeight(qBound(32,height,qBound(86,pages->height()/4,210)));
}
void syncQuestionButtons(const InputPtr &f){
    const auto choice=f->choices.value(f->index,-1);
    const bool last=f->index+1==f->questions.size();
    const bool nextTurn=f->mode!="rpc" && f->ended;
    const bool awaiting=f->mode=="next" && !f->ended;
    const bool canAct=!f->sending && !f->uncertain;
    for(int i=0;i<questionOptions.size();++i){
        auto *label=questionOptions[i]->findChild<QLabel*>();
        const QString name=choice==i?"optionChosen":"optionText";
        if(label->objectName()!=name){
            label->setObjectName(name);
            label->style()->unpolish(label);label->style()->polish(label);label->update();
        }
        questionOptions[i]->setChecked(choice==i);
        questionOptions[i]->setEnabled(canAct);
    }
    questionInput->setEnabled(canAct);
    questionBack->setVisible(f->index>0);
    questionBack->setEnabled(canAct);
    questionSkip->setEnabled(!f->sending);
    questionSkip->setText(f->mode=="rpc"?"跳过":"收起");
    questionSkip->setToolTip(f->mode=="rpc"?"跳过本组问题，不提交任何选项":"关闭这组问题，不发送回答");
    questionNext->setText(f->sending?"提交中…":!last?"下一题":nextTurn?"回复并继续":"提交回答");
    questionNext->setEnabled(canAct && !f->answer(f->index).trimmed().isEmpty() &&
        (!last || (ready && !loadingHistory && !awaiting && !f->blocked && !cancelRequested &&
                   (nextTurn?(!busy && !otherTurnRunning && !pendingUser && outgoing.isEmpty()):true))));
    const auto note=!f->problem.isEmpty()?f->problem:nextTurn?QString("将在原对话中开始新一轮。"):QString();
    questionNote->setText(note);
    questionNote->setVisible(!note.isEmpty());
}
void syncQuestionCard(){
    if(!questionCard)return;
    const auto f=currentForm();
    if(!f){
        if(!renderedQuestion.isEmpty()){
            questionCard->hide();
            renderedQuestion.clear();renderedPage=-1;
            QSignalBlocker guard(questionInput);questionInput->clear();
            questionTitle->clear();
            updateComposerHeightLimit();
        }
        return;
    }
    if(renderedQuestion!=f->id || renderedPage!=f->index){
        renderedQuestion=f->id;renderedPage=f->index;
        const auto q=f->question();
        questionHeading->setText(f->questions.size()>1?QString("等你回复   %1 / %2").arg(f->index+1).arg(f->questions.size()):QString("等你回复"));
        questionTitle->setText(q.value("question").toString());
        for(auto *old:std::as_const(questionOptions)){
            questionList->removeWidget(old);old->hide();old->deleteLater();
        }
        questionOptions.clear();
        const auto options=q.value("options").toArray();
        for(int i=0;i<options.size();++i){
            const auto entry=options.at(i).toObject();
            const auto name=entry.value("label").toString();
            auto *button=new QPushButton(questionList->parentWidget());
            button->setObjectName("option");button->setCheckable(true);button->setMinimumWidth(0);
            button->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            button->setAccessibleName(name);button->setToolTip(Qt::convertFromPlainText(entry.value("description").toString()));
            auto *layout=new QHBoxLayout(button);layout->setContentsMargins(10,4,10,4);
            auto *label=new QLabel(button);label->setTextFormat(Qt::PlainText);label->setText(name);
            label->setAttribute(Qt::WA_TransparentForMouseEvents);label->setWordWrap(true);
            label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);layout->addWidget(label);
            questionList->addWidget(button);questionOptions.append(button);
            connect(button,&QPushButton::clicked,this,[this,i]{selectQuestionOption(i);});
        }
        QSignalBlocker guard(questionInput);
        questionInput->setEchoMode(q.value("isSecret").toBool()?QLineEdit::Password:QLineEdit::Normal);
        questionInput->setPlaceholderText(options.isEmpty()?"输入回答":"也可以自己填写");
        questionInput->setText(f->typed.value(f->index));
        questionCard->show();fitQuestionCard();
        questionScroll->verticalScrollBar()->setValue(0);
        updateComposerHeightLimit();
    }
    syncQuestionButtons(f);
}
QJsonObject questionDiagnostic()const{
    const auto f=currentForm();
    if(!f)return {{"visible",false}};
    const bool fits=questionNext->geometry().right()<questionCard->width() && questionInput->width()>50 &&
                    questionScroll->horizontalScrollBar()->maximum()==0;
    return {{"requestId",f->id},{"mode",f->mode},{"count",int(f->questions.size())},{"index",f->index},
            {"title",f->question().value("question")},{"ready",questionNext->isEnabled()},
            {"sending",f->sending},{"visible",questionCard->isVisible()},{"fits",fits},
            {"choice",f->choices.value(f->index,-1)},{"hasText",!questionInput->text().isEmpty()}};
}
void submitQuestion(bool skip){
    const auto f=currentForm();
    if(!f || f->sending || quitting || !ready || fileKey(currentFile())!=documentKey)return;
    if(skip && f->mode!="rpc"){dismissQuestion(f);return;}
    if(!skip && !questionNext->isEnabled())return;
    if(!skip && f->index+1<f->questions.size()){
        ++f->index;syncQuestionCard();diagnostic();return;
    }
    QJsonObject answers;
    QStringList pairs;
    if(!skip){
        for(int i=0;i<f->questions.size();++i){
            const auto answer=f->answer(i);
            if(answer.trimmed().isEmpty()){f->index=i;syncQuestionCard();return;}
            const auto q=f->questions.at(i).toObject();
            answers.insert(q.value("id").toString(),answer);
            if(f->mode!="rpc")pairs.append(f->questions.size()==1?answer:QString("%1. %2").arg(i+1).arg(answer));
        }
    }
    if(f->mode!="rpc" && f->ended){
        if(skip || busy || loadingHistory || pendingUser || !outgoing.isEmpty() || otherTurnRunning ||
           threadReserved(threadId))return;
        // The answer is a new explicit user submission, not a queued correction.
        // Capture the current manuscript and leave the next draft and images alone.
        auto request=draftRequest();
        request.remove("images");
        request.insert("text",QString("针对上一轮问题，我的回答如下。\n")+pairs.join("\n"));
        request.insert("questionSource",QJsonObject{{"turnId",f->turn},{"itemId",f->item},{"mode",f->mode}});
        const auto error=modelSelectionError(request);
        if(!error.isEmpty()){f->problem=error;syncQuestionCard();return;}
        f->sending=true;busy=true;replyPhase=ReplyPhase::Preparing;cancelRequested=false;
        updateControls();
        captureSource([this,f,request](const QJsonObject &snapshot,const QString &error){
            if(cancelRequested || !error.isEmpty() || threadId!=f->thread || documentKey!=f->document ||
               !inputForms.contains(f) || fileKey(currentFile())!=documentKey){
                busy=false;cancelRequested=false;replyPhase=ReplyPhase::Idle;f->sending=false;
                f->problem=error.isEmpty()?QString("文稿或对话已变化，本次没有发送。"):error;
                updateControls();return;
            }
            outgoing={{"text",request.value("text")},{"threadId",threadId},{"previousTurn",f->turn},
                      {"clientMessageId",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"state","sending"}};
            saveDraft();persistOutgoing();
            dismissQuestion(f);
            beginTurn(snapshot,request);
        });
        return;
    }
    if(f->turn!=controlledTurn() && f->turn!=outgoing.value("turnId").toString()){
        f->problem="原轮次已变化，请先查看最新回复。";syncQuestionCard();return;
    }
    QJsonObject params{{"threadId",threadId},{"turnId",f->turn},{"requestId",f->id},{"itemId",f->item}};
    if(skip)params.insert("cancel",true);
    else params.insert("answers",answers);
    for(int i=0;i<f->questions.size();++i)if(f->questions.at(i).toObject().value("isSecret").toBool()){
        f->typed.remove(i);
        if(i==f->index){QSignalBlocker guard(questionInput);questionInput->clear();}
    }
    if(f->mode=="async")params.insert("clientMessageId",QUuid::createUuid().toString(QUuid::WithoutBraces));
    f->sending=true;f->problem.clear();
    // A user's explicit instruction to leave the manuscript unchanged also
    // blocks an older edit proposal if the reply races with completion.
    if(!skip && !editorEditToken.isEmpty()){
        for(const auto &answer:answers)
            if(EditOrigin::cancelsEdit(answer.toString()))editOrigin.cancelledByUser=true;
    }
    syncQuestionButtons(f);diagnostic();
    backend->call(f->mode=="rpc"?"answerUserInput":"answerAsyncQuestion",params,
        [this,f](const QJsonObject &result,const QString &error){
            if(!inputForms.contains(f))return;
            f->sending=false;
            const auto reason=result.value("steerReason").toString();
            if(error.isEmpty() && result.value("accepted").toBool()){
                if(f->mode=="async" && f->thread==threadId && f->document==documentKey && !loadingHistory){
                    QStringList lines;
                    for(int i=0;i<f->questions.size();++i)
                        lines.append(f->questions.at(i).toObject().value("question").toString()+"\n"+f->answer(i));
                    const auto text=lines.join("\n\n");
                    auto *reply=addMessage("user",text,"question-answer-"+f->id);
                    reply->turnId=f->turn;reply->awaitingHistoryId=true;reply->updateText(text,true);
                    scrollBottom();
                }
                dismissQuestion(f);return;
            }
            if(reason=="resolved"){
                if(f->thread==threadId && f->document==documentKey)
                    setStatus("这组问题已经处理或失效，未重复发送。");
                dismissQuestion(f);return;
            }
            if(reason=="desktopOwner"){
                f->blocked=!f->ended;
                f->problem=f->ended?QString():QString("桌面端暂未开放本轮回复。答案已保留，本轮结束后可直接在这里继续。");
            }else if(reason=="turnEnded"){
                f->ended=true;
                f->problem="本轮已结束。可以在原对话中回复并继续。";
            }else{
                f->uncertain=result.value("delivery")=="uncertain";
                f->problem=f->uncertain?QString("送达尚未确认，请先查看原对话。"):error.left(170);
            }
            updateControls();
        });
}
