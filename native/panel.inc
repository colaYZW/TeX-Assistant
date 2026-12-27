class BackendBridge : public QObject {
    Q_OBJECT
public:
    using Reply=std::function<void(const QJsonObject&,const QString&)>;
    QProcess *process;
    QJsonObject config;
    QByteArray buffer;
    QList<QByteArray> queued;
    QHash<int,Reply> pending;
    int nextId=1;
    bool stopping=false;
    BackendBridge(const QJsonObject &settings,QObject *parent):QObject(parent),config(settings) {
        process=new QProcess(this);
        process->setProcessChannelMode(QProcess::SeparateChannels);
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("PYTHONUTF8","1");environment.insert("PYTHONIOENCODING","utf-8");
        process->setProcessEnvironment(environment);
#ifdef Q_OS_WIN
        process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){
            args->flags |= CREATE_NO_WINDOW;
        });
#endif
        connect(process,&QProcess::started,this,[this]{
            for(const auto &line:queued)process->write(line);
            queued.clear();
        });
        connect(process,&QProcess::readyReadStandardOutput,this,[this]{
            buffer+=process->readAllStandardOutput();
            while(buffer.contains('\n')) {
                const int end=buffer.indexOf('\n');auto line=buffer.left(end);buffer.remove(0,end+1);
                const auto value=QJsonDocument::fromJson(line).object();
                if(value.contains("event")){emit eventReceived(value);continue;}
                const int id=value.value("id").toInt();
                if(!pending.contains(id))continue;
                auto callback=pending.take(id);
                callback(value.value("result").toObject(),value.value("error").toObject().value("message").toString());
            }
        });
        connect(process,&QProcess::readyReadStandardError,this,[this]{process->readAllStandardError();});
        connect(process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
            if(error==QProcess::FailedToStart)fail("无法启动 Codex 连接："+process->errorString());
        });
        connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int,QProcess::ExitStatus){
            fail(stopping?QString():QString("Codex 连接已关闭，重新展开侧栏可重连。"));
            bool normal=stopping;stopping=false;emit closed(normal);
        });
    }
    ~BackendBridge() override {
        disconnect(process,nullptr,this,nullptr);pending.clear();
        if(process->state()!=QProcess::NotRunning){
            process->write("{\"method\":\"close\"}\n");process->closeWriteChannel();
            if(!process->waitForFinished(1500)){process->kill();process->waitForFinished(1000);}
        }
    }
    void fail(const QString &error){
        auto callbacks=pending;pending.clear();queued.clear();buffer.clear();
        for(const auto &callback:callbacks)callback({},error.isEmpty()?QString("连接已关闭。"):error);
    }
    void call(const QString &method,const QJsonObject &params,Reply callback){
        if(stopping){callback({},"连接正在关闭，请稍后重新展开侧栏。");return;}
        const int id=nextId++;pending.insert(id,std::move(callback));
        const QByteArray data=QJsonDocument(QJsonObject{{"id",id},{"method",method},{"params",params}}).toJson(QJsonDocument::Compact)+'\n';
        if(process->state()==QProcess::Running)process->write(data);
        else {
            queued.append(data);
            if(process->state()==QProcess::NotRunning){
                process->setProgram(config.value("python").toString("python.exe"));
                const QString script=config.value("backendScript").toString(config.value("applicationRoot").toString()+"/backend/main.py");
                process->setArguments({"-u",script,"--config",configPath()});
                process->setWorkingDirectory(config.value("applicationRoot").toString());
                process->start();
            }
        }
    }
    void stop(){
        if(process->state()==QProcess::NotRunning)return;
        stopping=true;queued.clear();process->write("{\"method\":\"close\"}\n");process->closeWriteChannel();
    }
signals:
    void eventReceived(const QJsonObject&);
    void closed(bool normal);
};

static bool localImageUrl(const QUrl &url){
    static const QStringList suffixes={"png","jpg","jpeg","webp","bmp","gif","tif","tiff"};
    return url.isLocalFile() && suffixes.contains(QFileInfo(url.toLocalFile()).suffix().toLower());
}

// A copied file list can also advertise its URLs as plain text.
static bool isImageFileList(const QString &text,const QList<QUrl> &urls){
    if(!std::any_of(urls.begin(),urls.end(),localImageUrl))return false;
    QStringList urlText,paths;
    for(const auto &url:urls){
        if(!url.isLocalFile())return false;
        urlText.append(url.toDisplayString());
        paths.append(QDir::toNativeSeparators(url.toLocalFile()));
    }
    const auto normalized=QString(text).replace("\r\n","\n").trimmed();
    return normalized==urlText.join('\n') || normalized==paths.join('\n');
}

static bool hasPastedImage(const QMimeData *source){
    if(!source)return false;
    if(source->hasImage() || source->hasFormat("image/png") || source->hasFormat("image/jpeg"))return true;
    const auto urls=source->urls();
    return std::any_of(urls.begin(),urls.end(),localImageUrl);
}

// The Windows raster engine uses grayscale glyph masks on RGBA8888 surfaces.
// Render only the visible area of each text viewport to keep long replies cheap.
class GrayscaleTextEffect : public QGraphicsEffect {
public:
    explicit GrayscaleTextEffect(QWidget *viewport):QGraphicsEffect(viewport),viewport(viewport){}
    void setBackground(const QColor &color){
        if(background==color)return;
        background=color;
        update();
    }
protected:
    void draw(QPainter *painter)override{
        QRect visible=viewport->visibleRegion().boundingRect();
        if(painter->hasClipping())visible=visible.intersected(painter->clipBoundingRect().toAlignedRect());
        if(visible.isEmpty())return;
        const auto transform=painter->deviceTransform();
        const auto pixels=transform.mapRect(QRectF(visible)).toAlignedRect();
        const auto origin=transform.inverted().map(QPointF(pixels.topLeft()));
        // The editable viewport needs an opaque background for Qt's caret inversion.
        QImage image(pixels.size(),background.isValid()?QImage::Format_RGBX8888:QImage::Format_RGBA8888_Premultiplied);
        if(image.isNull()){drawSource(painter);return;}
        image.setDevicePixelRatio(painter->device()->devicePixelRatioF());
        image.fill(background.isValid()?background:QColor(Qt::transparent));
        {
            QPainter textPainter(&image);
            textPainter.translate(-origin);
            drawSource(&textPainter);
        }
        painter->drawImage(origin,image);
    }
private:
    QWidget *const viewport;
    QColor background;
};

class Composer : public QPlainTextEdit {
    Q_OBJECT
public:
    static constexpr int minimumInputHeight=34;
    static constexpr int maximumInputHeight=540;
    bool canSubmit=true,canAlternate=false,composing=false;
    explicit Composer(QWidget *parent) : QPlainTextEdit(parent),textEffect(new GrayscaleTextEffect(viewport())) {
        setFrameShape(QFrame::NoFrame);
        viewport()->setGraphicsEffect(textEffect);
        viewport()->setCursor(Qt::IBeamCursor);
        setCursorWidth(2);
        setTabChangesFocus(true);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        document()->setDocumentMargin(1);
        connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
                this, [this]{ fitText(); });
        fitText();
    }
    void setCanvasColor(const QColor &color){textEffect->setBackground(color);}
    int manualHeight() const {return preferredHeight;}
    int heightLimit() const {return availableHeight;}
    void setManualHeight(int height){
        preferredHeight=height>0?qBound(minimumInputHeight,height,maximumInputHeight):0;
        fitText();
    }
    void setHeightLimit(int height){
        availableHeight=qBound(minimumInputHeight,height,maximumInputHeight);
        fitText();
    }
    void fitText() {
        const int line=qMax(fontMetrics().height(),fontMetrics().lineSpacing());
        const int natural=qBound(minimumInputHeight,qBound(2,document()->lineCount(),5)*line+6,146);
        const int height=qMin(availableHeight,preferredHeight>0?preferredHeight:natural);
        if (minimumHeight() != height || maximumHeight() != height) setFixedHeight(height);
    }
    void insertFromMimeData(const QMimeData *source) override {
        if(!source)return;
        const auto text=source->hasText()?source->text():QString();
        if(!text.trimmed().isEmpty() && !isImageFileList(text,source->urls()))insertPlainText(text);
        else if(hasPastedImage(source))emit imagePasted(source);
        else QPlainTextEdit::insertFromMimeData(source);
    }
protected:
    bool canInsertFromMimeData(const QMimeData *source) const override {
        return hasPastedImage(source) || QPlainTextEdit::canInsertFromMimeData(source);
    }
    void resizeEvent(QResizeEvent *event) override {
        QPlainTextEdit::resizeEvent(event);
        fitText();
    }
    void keyPressEvent(QKeyEvent *event) override {
        if((event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) && !composing){
            const auto modifiers=event->modifiers();
            if(canAlternate && modifiers.testFlags(Qt::ControlModifier|Qt::ShiftModifier)){
                emit submit(true);event->accept();return;
            }
            if(canSubmit && !modifiers.testFlag(Qt::ShiftModifier)){
                emit submit(false);event->accept();return;
            }
        }
        QPlainTextEdit::keyPressEvent(event);
    }
    void inputMethodEvent(QInputMethodEvent *event) override {
        composing=!event->preeditString().isEmpty();QPlainTextEdit::inputMethodEvent(event);
    }
signals:
    void submit(bool alternate);
    void imagePasted(const QMimeData *source);
private:
    GrayscaleTextEffect *const textEffect;
    int preferredHeight=0,availableHeight=maximumInputHeight;
};

class ComposerGrip : public QWidget {
    Q_OBJECT
public:
    explicit ComposerGrip(QWidget *parent):QWidget(parent){
        setFixedHeight(9);
        setCursor(Qt::SizeVerCursor);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName("调节输入框高度");
        setToolTip("向上或向下拖动调节高度，双击恢复自动高度");
    }
signals:
    void dragStarted();
    void heightDelta(int pixels);
    void dragFinished();
    void autoHeightRequested();
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(hasFocus()?QPalette::Highlight:QPalette::Mid));
        painter.drawRoundedRect(QRectF((width()-30)/2.0,(height()-3)/2.0,30,3),1.5,1.5);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(event->button()!=Qt::LeftButton){QWidget::mousePressEvent(event);return;}
        startY=event->globalPosition().y();
        dragging=true;
        emit dragStarted();
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if(!dragging){QWidget::mouseMoveEvent(event);return;}
        emit heightDelta(qRound(startY-event->globalPosition().y()));
        event->accept();
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if(event->button()!=Qt::LeftButton || !dragging){QWidget::mouseReleaseEvent(event);return;}
        dragging=false;
        emit dragFinished();
        event->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if(event->button()!=Qt::LeftButton){QWidget::mouseDoubleClickEvent(event);return;}
        dragging=false;
        emit autoHeightRequested();
        event->accept();
    }
    void keyPressEvent(QKeyEvent *event) override {
        if(event->key()!=Qt::Key_Up && event->key()!=Qt::Key_Down){QWidget::keyPressEvent(event);return;}
        emit dragStarted();
        emit heightDelta(event->key()==Qt::Key_Up?16:-16);
        emit dragFinished();
        event->accept();
    }
private:
    bool dragging=false;
    qreal startY=0;
};

// The host's window-wide shortcuts must not take over a focused reply.
static bool keepTextSelectionShortcut(QEvent *event){
    if(event->type()!=QEvent::ShortcutOverride)return false;
    auto *key=static_cast<QKeyEvent*>(event);
    if(!key->matches(QKeySequence::Copy) && !key->matches(QKeySequence::SelectAll))return false;
    key->accept();
    return true;
}

class GrowingBrowser : public QTextBrowser {
    Q_OBJECT
public:
    explicit GrowingBrowser(QWidget *parent):QTextBrowser(parent){
        viewport()->setGraphicsEffect(new GrayscaleTextEffect(viewport()));
        setObjectName("codexMessageText");
        setFrameShape(QFrame::NoFrame);setReadOnly(true);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        setOpenExternalLinks(false);setOpenLinks(false);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        document()->setDocumentMargin(0);
        connect(document()->documentLayout(),&QAbstractTextDocumentLayout::documentSizeChanged,this,[this]{adjustHeight();});
        connect(this,&QTextBrowser::anchorClicked,this,[](const QUrl &url){
            if(url.scheme()=="https" || url.scheme()=="http")QDesktopServices::openUrl(url);
        });
    }
    void adjustHeight(){
        if(updatingDocument)return;
        const int wanted=qBound(1,contentHeight(),120000);
        if(minimumHeight()!=wanted || maximumHeight()!=wanted)setFixedHeight(wanted);
    }
protected:
    bool event(QEvent *event)override{
        return keepTextSelectionShortcut(event) || QTextBrowser::event(event);
    }
    bool updatingDocument=false;
    virtual int contentHeight()const{
        return qCeil(document()->documentLayout()->documentSize().height());
    }
    void resizeEvent(QResizeEvent *event) override {
        QTextBrowser::resizeEvent(event);
        adjustWidthAndHeight();
        if(event->oldSize().width()!=event->size().width())
            QTimer::singleShot(0,this,[this]{adjustWidthAndHeight();});
    }
    QVariant loadResource(int,const QUrl&) override {return {};}
private:
    void adjustWidthAndHeight(){
        if(document()->textWidth()!=viewport()->width())document()->setTextWidth(viewport()->width());
        adjustHeight();
    }
};

#include "rendering.inc"

class TurnActivity : public QFrame {
public:
    explicit TurnActivity(QWidget *parent):QFrame(parent){
        setObjectName("codexTurnActivity");
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,6);
        layout->setSpacing(4);
        disclosure=new QToolButton(this);
        disclosure->setObjectName("codexActivityToggle");
        disclosure->setCheckable(true);
        disclosure->setAccessibleName("展开处理过程");
        layout->addWidget(disclosure,0,Qt::AlignLeft);
        connect(disclosure,&QToolButton::toggled,this,[this](bool expanded){
            updateLabel();
            disclosure->setAccessibleName(expanded?"收起处理过程":"展开处理过程");
            if(!expanded){
                if(details){details->hide();details->deleteLater();details=nullptr;}
                return;
            }
            details=new GrowingBrowser(this);
            details->setObjectName("codexActivityText");
            details->setAccessibleName("处理过程");
            this->layout()->addWidget(details);
            showNotes();
        });
        updateLabel();
    }
    void setNote(const QString &id,const QString &text,bool prepend){
        if(text.isEmpty() || notes.value(id)==text)return;
        if(!notes.contains(id)){
            if(prepend)order.prepend(id);else order.append(id);
        }
        notes.insert(id,text);
        if(disclosure->isChecked())showNotes();
    }
    void setDuration(const QJsonValue &value){
        if(!value.isDouble())return;
        seconds=qMax(qint64(0),value.toInteger()/1000);
        updateLabel();
    }
private:
    QToolButton *disclosure;
    GrowingBrowser *details=nullptr;
    QStringList order;
    QHash<QString,QString> notes;
    qint64 seconds=-1;
    void showNotes(){
        QStringList text;
        for(const auto &id:order)text.append(notes.value(id));
        details->setPlainText(text.join("\n\n"));
        details->adjustHeight();
    }
    void updateLabel(){
        QString label="处理过程";
        if(seconds>=0){
            const auto minutes=seconds/60;
            label=minutes?QString("用时 %1 分钟 %2 秒").arg(minutes).arg(seconds%60):
                          QString("用时 %1 秒").arg(seconds);
        }
        disclosure->setText(label+(disclosure->isChecked()?"  ⌄":"  ›"));
    }
};

static const QString editorFence="```texstudio-edit";

static qsizetype editBlockOffset(const QString &text){
    static const QRegularExpression marker("(?m)^```texstudio-edit[ \\t]*\\r?$");
    return marker.match(text).capturedStart();
}

static QJsonObject texstudioEdit(const QString &text){
    const auto offset=editBlockOffset(text);
    auto payload=text.trimmed();
    if(offset>=0){
        const auto newline=text.indexOf('\n',offset);
        if(newline<0)return {};
        payload=text.mid(newline+1).trimmed();
        static const QRegularExpression endFence(
            R"(\r?\n[ \t]*```[ \t]*(?:\s*<heartbeat><decision>DONT_NOTIFY</decision></heartbeat>)?$)");
        const auto end=endFence.match(payload);
        if(!end.hasMatch())return {};
        payload=payload.left(end.capturedStart()).trimmed();
    }
    if(!payload.startsWith('{'))return {};
    auto plan=QJsonDocument::fromJson(payload.toUtf8()).object();
    if(!plan.contains("edits") && plan.value("files").isArray())plan.insert("edits",QJsonArray{});
    if(plan.value("type").toString()!="texstudio-edit" || !plan.value("edits").isArray())return {};
    if(offset<0 && !plan.value("summary").isString())return {};
    if(offset>=0 && plan.contains("token") && !plan.value("token").isString())return {};
    return plan;
}

class MessageWidget : public QWidget {
    Q_OBJECT
public:
    QString text,role,itemId,turnId,phase,code,displayedText,reviewSuggestion;
    QJsonObject snapshot,retryRequest,editResult;
    QJsonArray reviewEdits;
    GrowingBrowser *browser=nullptr;
    RichReply *richReply=nullptr;
    QPushButton *review=nullptr,*retryEdit=nullptr;
    QFrame *editReceipt=nullptr;
    QLabel *editOutcome=nullptr,*editLocation=nullptr,*editProblem=nullptr,*projectList=nullptr;
    QToolButton *editDiff=nullptr,*editLocate=nullptr,*editUndo=nullptr;
    QWidget *editActions=nullptr;
    QGridLayout *receiptGrid=nullptr;
    bool compactReceipt=false;
    QLabel *buildStatus=nullptr,*buildDetail=nullptr;
    QToolButton *buildLog=nullptr,*buildRetry=nullptr;
    QString editLocationText;
    QToolButton *copyReply=nullptr;
    QWidget *messageActions=nullptr;
    QLabel *deliveryStatus=nullptr;
    QFrame *bubble;
    QTimer renderTimer,copyFeedback;
    QColor ink;
    int preferredWidth=120,imageCount=0;
    bool final=false,awaitingHistoryId=false;
    MessageWidget(const QString &who,const QString &content,const QJsonObject &context,
                  const QColor &textColor,const QFont &font,int attachments,QWidget *parent,bool completed=false):
        QWidget(parent),text(content),role(who),snapshot(context),ink(textColor),imageCount(attachments){
        final=completed;
        auto *row=new QHBoxLayout(this);
        row->setContentsMargins(0,0,0,0);
        row->setSpacing(0);
        bubble=new QFrame(this);
        bubble->setObjectName(who=="user"?"codexUserBubble":"codexAssistantBody");
        auto *layout=new QVBoxLayout(bubble);
        if(who=="user"){
            row->addStretch(1);
            row->addWidget(bubble,100,Qt::AlignVCenter);
            bubble->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            layout->setContentsMargins(14,10,14,10);
        }else{
            row->addWidget(bubble,1);
            layout->setContentsMargins(0,0,0,1);
        }
        layout->setSpacing(7);
        if(who=="user"){
            browser=new GrowingBrowser(bubble);
            browser->setFont(font);
            browser->document()->setDefaultFont(font);
            browser->setAccessibleName("你的提问");
            layout->addWidget(browser);
            deliveryStatus=new QLabel(bubble);
            deliveryStatus->setObjectName("codexRunStatus");
            deliveryStatus->hide();
            layout->addWidget(deliveryStatus,0,Qt::AlignRight);
        }else{
            richReply=new RichReply(font,textColor,bubble);
            richReply->setAccessibleName("Codex 回复");
            richReply->changed=[this]{emit rendered();};
            layout->addWidget(richReply);
            messageActions=new QWidget(bubble);
            auto *actions=new QHBoxLayout(messageActions);
            actions->setContentsMargins(0,0,0,0);
            actions->setSpacing(6);
            copyReply=new QToolButton(messageActions);
            copyReply->setObjectName("codexCopyReply");
            copyReply->setFixedSize(25,25);
            copyReply->setIconSize(QSize(15,15));
            copyReply->setAccessibleName("复制回复");
            review=new QPushButton("审阅修改",messageActions);
            review->setObjectName("codexReviewSuggestion");
            actions->addWidget(copyReply);
            actions->addWidget(review);
            actions->addStretch();
            layout->addWidget(messageActions);
            copyFeedback.setSingleShot(true);
            connect(&copyFeedback,&QTimer::timeout,this,&MessageWidget::updateCopyIcon);
            connect(copyReply,&QToolButton::clicked,this,[this]{
                QApplication::clipboard()->setText(displayedText);
                copyFeedback.start(1200);
                updateCopyIcon();
            });
            connect(review,&QPushButton::clicked,this,[this]{emit reviewRequested(code,snapshot);});
            updateCopyIcon();
        }
        renderTimer.setSingleShot(true);renderTimer.setInterval(100);
        connect(&renderTimer,&QTimer::timeout,this,&MessageWidget::render);
        render();
    }
    QString deliveryText()const{return deliveryStatus?deliveryStatus->text():QString();}
    // Ordinary replies never need a receipt grid or build/undo controls.
    void ensureReceipt(){
        if(editReceipt || role!="assistant")return;
        editReceipt=new QFrame(bubble);
        editReceipt->setObjectName("codexEditReceipt");
        const auto receiptLayout=new QVBoxLayout(editReceipt);
        receiptLayout->setContentsMargins(0,4,0,0);
        receiptLayout->setSpacing(4);
        receiptGrid=new QGridLayout;
        receiptGrid->setHorizontalSpacing(5);
        receiptGrid->setVerticalSpacing(3);
        receiptGrid->setColumnStretch(1,1);
        receiptLayout->addLayout(receiptGrid);
        editOutcome=new QLabel(editReceipt);
        editOutcome->setObjectName("codexEditOutcome");
        editLocation=new QLabel(editReceipt);
        editLocation->setObjectName("codexEditLocation");
        editLocation->setTextFormat(Qt::PlainText);
        editLocation->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        editActions=new QWidget(editReceipt);
        auto *actionRow=new QHBoxLayout(editActions);
        actionRow->setContentsMargins(0,0,0,0);
        actionRow->setSpacing(4);
        editDiff=new QToolButton(editActions);
        editLocate=new QToolButton(editActions);
        editUndo=new QToolButton(editActions);
        editDiff->setAccessibleName("查看差异");
        editLocate->setAccessibleName("定位到文稿");
        editUndo->setText("撤销本轮");
        editUndo->setAccessibleName("撤销本轮改稿，保留其他编辑");
        for(auto *button:{editDiff,editLocate,editUndo}){
            button->setObjectName("codexEditAction");
            button->setToolTip(button->accessibleName());
            actionRow->addWidget(button);
        }
        receiptGrid->addWidget(editOutcome,0,0);
        receiptGrid->addWidget(editLocation,0,1);
        receiptGrid->addWidget(editActions,0,2,Qt::AlignRight);
        projectList=new QLabel(editReceipt);
        projectList->setObjectName("codexEditLocation");
        projectList->setTextFormat(Qt::PlainText);
        projectList->setWordWrap(true);
        projectList->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        projectList->hide();
        receiptLayout->addWidget(projectList);
        editProblem=new QLabel(editReceipt);
        editProblem->setObjectName("codexEditProblem");
        editProblem->setTextFormat(Qt::PlainText);
        editProblem->setWordWrap(true);
        receiptLayout->addWidget(editProblem);
        retryEdit=new QPushButton("基于最新文稿重试",editReceipt);
        retryEdit->setObjectName("codexRetryEdit");
        retryEdit->hide();
        receiptLayout->addWidget(retryEdit,0,Qt::AlignLeft);
        buildStatus=new QLabel(editReceipt);
        buildStatus->setObjectName("codexEditOutcome");
        buildStatus->setTextFormat(Qt::PlainText);
        buildStatus->setWordWrap(true);
        buildDetail=new QLabel(editReceipt);
        buildDetail->setObjectName("codexEditProblem");
        buildDetail->setTextFormat(Qt::RichText);
        buildDetail->setTextInteractionFlags(Qt::TextBrowserInteraction);
        connect(buildDetail,&QLabel::linkActivated,this,&MessageWidget::buildLocateRequested);
        buildDetail->setWordWrap(true);
        buildDetail->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        auto *buildActions=new QHBoxLayout;
        buildActions->setSpacing(6);
        buildLog=new QToolButton(editReceipt);
        buildRetry=new QToolButton(editReceipt);
        buildLog->setText("查看日志");
        buildRetry->setText("重新编译");
        for(auto *button:{buildLog,buildRetry}){
            button->setObjectName("codexEditAction");
            buildActions->addWidget(button);
            button->hide();
        }
        buildActions->addStretch();
        receiptGrid->addWidget(buildStatus,1,0,1,3);
        receiptLayout->addWidget(buildDetail);
        receiptLayout->addLayout(buildActions);
        buildStatus->hide();
        buildDetail->hide();
        connect(buildLog,&QToolButton::clicked,this,&MessageWidget::buildLogRequested);
        connect(buildRetry,&QToolButton::clicked,this,&MessageWidget::buildRetryRequested);
        bubble->layout()->addWidget(editReceipt);
        editReceipt->hide();
        updateReceiptWidth();
        connect(retryEdit,&QPushButton::clicked,this,[this]{emit retryRequested();});
        connect(editDiff,&QToolButton::clicked,this,&MessageWidget::editDiffRequested);
        connect(editLocate,&QToolButton::clicked,this,&MessageWidget::editLocateRequested);
        connect(editUndo,&QToolButton::clicked,this,&MessageWidget::editUndoRequested);
    }
    void setEditOutcome(const QJsonObject &result){
        ensureReceipt();
        if(!editOutcome)return;
        editResult=result;
        const auto state=result.value("state").toString();
        const auto detail=result.value("detail").toString();
        const bool failed=result.value("failed").toBool();
        const bool pending=state=="pending";
        const bool reverted=state=="reverted",changed=state=="changed";
        const bool filesPending=state=="filesPending";
        const bool recovering=filesPending || state=="recovery";
        QString summary=reverted?"已撤销":changed?"改动待核对":failed?"未应用":pending?"已应用，待保存":state=="saved"?"已应用并保存":
            detail.contains("并保存")?"已应用并保存":"已应用，待保存";
        editOutcome->setToolTip(reverted || changed?detail:pending?"Ctrl+S 保存文稿":failed?QString():"本轮改稿已保存到磁盘");
        styleState(editOutcome,"problem",failed || recovering);
        editLocationText=QFileInfo(result.value("file").toString()).fileName();
        QStringList fileNames;
        for(const auto &file:result.value("projectFiles").toArray())fileNames.append(file.toString());
        const bool onlyFiles=result.value("onlyFiles").toBool();
        if(onlyFiles && !fileNames.isEmpty()){
            editLocationText=fileNames.join("、");
            if(!reverted && !failed)summary="已保存项目文件";
        }
        if(recovering){
            summary=filesPending?"正文已撤回，文件待恢复":"项目待核对";
            editOutcome->setToolTip(detail);
        }
        const auto hunks=result.value("hunks").toArray();
        if(!hunks.isEmpty()){
            const auto target=hunks.first().toObject().value("newTarget").toObject();
            editLocationText+=QString("  第 %1 行").arg(target.value("line").toInt());
            if(!changed && !reverted && !recovering)summary+=QString(" · %1 处").arg(hunks.size());
        }else if(result.contains("line"))editLocationText+=QString("  原第 %1 行").arg(result.value("line").toInt());
        if(result.value("build").toObject().value("state")=="superseded"){
            summary="原修改待核对";
            editOutcome->setToolTip("本轮曾写入文稿，后续保存的内容已变化。");
        }
        editOutcome->setText(summary);
        editLocation->setToolTip(editLocationText);
        editLocation->setAccessibleName(editLocationText);
        projectList->setText((recovering?QString("待核对文件 · "):QString("项目文件 · "))+fileNames.join("、"));
        projectList->setVisible(!fileNames.isEmpty() && !reverted && !failed && (recovering || !onlyFiles || fileNames.size()>1));
        editProblem->setVisible(!detail.isEmpty() && (failed || pending || changed || recovering));
        editProblem->setText(detail);
        styleState(editProblem,"problem",failed);
        editDiff->setVisible(!hunks.isEmpty());
        editLocate->setVisible(!hunks.isEmpty() && !reverted && !changed && !recovering);
        retryEdit->setVisible(failed && !recovering && !retryRequest.isEmpty());
        const auto build=result.value("build").toObject();
        const auto buildState=build.value("state").toString();
        const bool undoable=!result.value("undo").toString().isEmpty() ||
            !result.value("projectReceipt").toObject().value("id").toString().isEmpty();
        editUndo->setVisible((undoable || recovering) && !reverted && !changed);
        editUndo->setText(recovering?"恢复文件":"撤销本轮");
        editUndo->setAccessibleName(recovering?"核对引用并恢复本轮项目文件":"撤销本轮改稿，保留其他编辑");
        editUndo->setToolTip(fileNames.isEmpty()?"撤销本轮改稿，保留其他编辑":"一并撤销本轮项目文件与正文修改，新建文件会移除");
        if(recovering)editUndo->setToolTip("核对最新正文和文件引用，恢复本轮项目文件，不再次撤销正文");
        editUndo->setEnabled(buildState!="running" && buildState!="queued");
        editActions->setVisible(!hunks.isEmpty() || !editUndo->isHidden());
        const bool buildFailed=buildState=="failed";
        const bool unverified=buildState=="unverified";
        const bool superseded=buildState=="superseded";
        const auto success=build.value("latestOnly").toBool()?QString("最新稿 PDF 已更新"):
            build.value("pdf").toString().isEmpty()?QString("编译成功"):QString("PDF 已更新");
        const QString label=buildState=="running"?"编译中":buildState=="success"?success:buildFailed?"编译失败":
            superseded?"PDF 未归入本轮":
            unverified?"PDF 更新未确认":
            buildState=="queued"?"等待当前构建结束":buildState=="waiting_save"?"保存后自动编译":QString();
        buildStatus->setText(label);
        auto buildTip=build.value("root").toString();
        if(buildState=="success" && !build.value("pdf").toString().isEmpty()){
            buildTip+="\nPDF 已更新 · "+build.value("pdf").toString();
            if(build.value("previewRefreshRequested").toBool())buildTip+="\n已请求刷新预览";
        }
        buildStatus->setToolTip(buildTip);
        buildStatus->setVisible(!label.isEmpty());
        styleState(buildStatus,"problem",buildFailed);
        auto buildMessage=build.value("detail").toString().toHtmlEscaped();
        const auto errorFile=build.value("errorFile").toString();
        if(!errorFile.isEmpty()){
            QString location=QFileInfo(errorFile).fileName().toHtmlEscaped();
            const int line=build.value("line").toInt();
            if(line>0)location=QString("<a href='codex-error-line'>%1 第 %2 行</a>").arg(location).arg(line);
            buildMessage=location+"<br>"+buildMessage;
        }
        buildDetail->setText(buildMessage);
        buildDetail->setToolTip(errorFile);
        buildDetail->setVisible((buildFailed || unverified || superseded || build.value("latestOnly").toBool()) && !buildMessage.isEmpty());
        styleState(buildDetail,"problem",buildFailed);
        buildLog->setVisible((buildFailed || unverified) && !build.value("log").toString().isEmpty());
        buildRetry->setText(superseded?"编译最新稿":"重新编译");
        buildRetry->setVisible((buildFailed || unverified || superseded) && state=="saved");
        editReceipt->show();
        updateReceiptWidth();
        emit rendered();
    }
    void setDeliveryStatus(const QString &status){
        if(!deliveryStatus)return;
        deliveryStatus->setText(status);
        deliveryStatus->setVisible(!status.isEmpty());
    }
    void updateText(const QString &value,bool complete){
        text=value;final=complete;
        if(complete){renderTimer.stop();render();}else if(!renderTimer.isActive())renderTimer.start(qBound(100,int(text.size()/160)+100,400));
    }
    void setInk(const QColor &textColor){
        if(ink==textColor)return;
        ink=textColor;
        if(browser)colorDocument();
        if(richReply){richReply->ink=ink;richReply->setContent(displayedText,true);}
        updateCopyIcon();
    }
    void setTextFont(const QFont &font){
        if(browser){browser->setFont(font);browser->document()->setDefaultFont(font);render();}
        else if(richReply && richReply->textFont!=font){richReply->textFont=font;richReply->setContent(displayedText,true);}
    }
    int textPixelSize()const{return browser?browser->document()->defaultFont().pixelSize():richReply->textFont.pixelSize();}
    void setReviewSuggestion(const QString &value,const QJsonObject &context,const QJsonArray &edits){
        reviewSuggestion=value;
        snapshot=context;
        reviewEdits=edits;
        render();
    }
    void render(){
        const bool user=role=="user";
        const auto blockOffset=user?-1:editBlockOffset(text);
        const auto legacyEdit=!user && final && blockOffset<0?texstudioEdit(text):QJsonObject{};
        displayedText=text;
        if(blockOffset>=0)displayedText=text.left(blockOffset).trimmed();
        else if(!legacyEdit.isEmpty())displayedText=legacyEdit.value("summary").toString();
        else if(!user && !final){
            const auto line=text.lastIndexOf('\n')+1;
            const auto tail=text.mid(line);
            if(tail.size()>=3 && editorFence.startsWith(tail))displayedText=text.left(line).trimmed();
        }
        if(!user){
            static constexpr QStringView footer=u"<heartbeat><decision>DONT_NOTIFY</decision></heartbeat>";
            const auto answer=QStringView(displayedText).trimmed();
            const auto line=answer.lastIndexOf(u'\n')+1;
            const auto tail=answer.mid(line).trimmed();
            if(tail==footer || (!final && !tail.isEmpty() && footer.startsWith(tail)))
                displayedText=answer.left(line).trimmed().toString();
        }
        if(user && imageCount>0){
            const auto label=QString("图片 %1 张").arg(imageCount);
            displayedText=displayedText.isEmpty()?label:label+"\n\n"+displayedText;
        }
        if(user){
            browser->document()->setLayoutEnabled(false);
            browser->setPlainText(displayedText);
            colorDocument();browser->document()->setLayoutEnabled(true);
            preferredWidth=48;
            for(const auto &line:displayedText.left(512).split('\n'))
                preferredWidth=qMax(preferredWidth,browser->fontMetrics().horizontalAdvance(line)+30);
            fitBubble();
            browser->adjustHeight();
        }else richReply->setContent(displayedText);
        code=reviewSuggestion;
        if(final && review && code.isNull() && legacyEdit.isEmpty() && blockOffset<0 && snapshot.contains("scope")){
            static const QRegularExpression fence("```(?:latex|tex)?[ \\t]*\\r?\\n([\\s\\S]*?)```",QRegularExpression::CaseInsensitiveOption);
            auto match=fence.match(text);
            if(match.hasMatch())code=match.captured(1);
        }
        if(messageActions){
            const bool canCopy=final && !displayedText.trimmed().isEmpty();
            copyReply->setVisible(canCopy);
            review->setVisible(!code.isNull());
            messageActions->setVisible(canCopy || !code.isNull());
        }
        if(browser){
            layout()->activate();
            QTimer::singleShot(0,this,[this]{browser->adjustHeight();layout()->activate();});
        }
        emit rendered();
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        fitBubble();
        updateReceiptWidth();
    }
    void updateReceiptWidth(){
        if(!editLocation)return;
        const bool compact=width()<428;
        if(compact!=compactReceipt){
            compactReceipt=compact;
            receiptGrid->removeWidget(editActions);
            if(compact)receiptGrid->addWidget(editActions,2,0,1,3,Qt::AlignLeft);
            else receiptGrid->addWidget(editActions,0,2,Qt::AlignRight);
        }
        editDiff->setText(compact?"差异":"查看差异");
        editLocate->setText(compact?"定位":"定位到文稿");
        const auto room=width()-editOutcome->sizeHint().width()-20-
            (compact || editActions->isHidden()?0:editActions->sizeHint().width()+8);
        editLocation->setText(editLocation->fontMetrics().elidedText(editLocationText,Qt::ElideMiddle,qMax(0,room)));
    }
    void fitBubble() {
        if(role!="user")return;
        // Avoid a trailing one- or two-character line for short questions.
        const int normal=width()-qMax(30,width()/6);
        const int available=qMax(48,preferredWidth<=width()-12?preferredWidth:normal);
        const int widthHint=qMin(available,preferredWidth);
        if(bubble->maximumWidth()!=widthHint)bubble->setMaximumWidth(widthHint);
    }
    void colorDocument(){
        QTextCursor cursor(browser->document());
        cursor.select(QTextCursor::Document);
        QTextCharFormat format;
        format.setForeground(ink);
        cursor.mergeCharFormat(format);
    }
    void updateCopyIcon(){
        if(!copyReply)return;
        QColor color=ink;
        color.setAlpha(190);
        const bool copied=copyFeedback.isActive();
        copyReply->setIcon(sidebarGlyph(copied?SidebarGlyph::Check:SidebarGlyph::Copy,color));
        copyReply->setToolTip(copied?"已复制":"复制回复");
    }
signals:
    void retryRequested();
    void editDiffRequested();
    void editLocateRequested();
    void editUndoRequested();
    void buildLocateRequested();
    void buildLogRequested();
    void buildRetryRequested();
    void reviewRequested(const QString&,const QJsonObject&);
    void rendered();
};
