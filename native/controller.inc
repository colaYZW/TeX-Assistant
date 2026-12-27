class SidebarController : public QObject {
    Q_OBJECT
public:
    QMainWindow *window;
    QDockWidget *dock;
    QAction *toggle,*channel=nullptr,*testAction=nullptr;
    QHash<QString,QPointer<QWidget>> streamingProbe;
    QToolButton *toolbarButton=nullptr;
    QMenu *toolbarIconMenu=nullptr;
    QPointer<QAction> hostAction;
    bool runningHostMacro=false;
    QJsonObject config;
    BackendBridge *backend;
    QSettings *preferences;
    QStackedWidget *pages;
    ConversationTabs *threadPicker;
    QPointer<QDialog> historyDialog;
    QComboBox *projectFilter=nullptr;
    QToolButton *desktopOpenButton=nullptr;
    QPushButton *deliveryButton=nullptr;
    QJsonObject outgoing;
    QString feedbackStatusTurn,feedbackStatusReason;
    bool checkingDelivery=false;
    QLineEdit *historySearch=nullptr;
    QListWidget *historyList=nullptr;
    QLabel *historyStatus=nullptr;
    QPushButton *historyMore=nullptr;
    quint64 listRequest=0;
    QToolButton *newButton,*historyButton,*detachButton,*clearSelectionButton,*sendButton,*modelButton,*collapseButton;
    ContextUsageRing *contextRing;
    QString contextModel,contextTurn,previousModelContextTurn;
    QToolButton *displayButton,*queueButton;
    QMenu *displayMenu,*queueMenu;
    ModelPicker *modelMenu;
    QAction *installedVersionAction,*pendingVersionAction,*updateStatusAction,*updateRetryAction;
    QPushButton *attachButton,*selectionButton;
    QScrollArea *scroll;
    QPointer<QWidget> chatViewport;
    QPointer<QToolButton> jumpLatest;
    QWidget *messageBody;
    QVBoxLayout *messageLayout;
    QPushButton *olderButton;
    QWidget *welcome;
    QLabel *status,*runStatus,*reviewTitle,*previewNote;
    Composer *composer;
    ComposerGrip *composerGrip;
    QWidget *composerBottom,*composerBody,*imageRow;
    QGridLayout *imageGrid;
    QFrame *composeFrame,*documentRow,*selectionRow,*previewFrame;
    QBoxLayout *attachmentLayout;
    QPlainTextEdit *selectionPreview;
    QTextBrowser *diffView;
    QLabel *diffProblem;
    QComboBox *diffLocation;
    QPushButton *applyButton;
    QFileSystemWatcher editSaveWatcher;
    QHash<QString,QSet<QString>> pendingEditSaves;
    SidebarBuild *editorBuild=nullptr;
    QTimer sourceFallbackTimer,selectionTimer,searchTimer,historyTimer,reconnectTimer;
    static constexpr int draftCheckpointMs=1500;
    QTimer draftSaveTimer,draftCheckpointTimer;
    QElapsedTimer draftDirtyAge;
    bool loadingDraft=false;
    int composerCharacters=1; // QTextDocument counts the final paragraph separator.
    QElapsedTimer lastReconnect;
    QPointer<QWidget> sourceEditor,sourceViewport;
    QList<QMetaObject::Connection> editorSignals;
    QJsonObject sourceState;
    QString observedFile;
    bool attachContext=true,selectionDismissed=false,sendShowsStop=false,watchingCursor=false,previewingDocument=false;
    bool selectionFallback=false;
    bool composerCollapsed=false;
    int composerDragStart=0,composerDragPreference=0;
    QIcon documentIcon,selectionIcon,attachIcon,sendIcon,stopIcon,collapseIcon,expandIcon;
    QString modelId,modelName,effortId,serviceTier;
    QString threadModel,threadEffort,threadTier,configuredModel,configuredEffort,configuredTier;
    QString desktopSettingsThread,modelSettingsTurn;
    int chatFontSize=16;
    QJsonArray models;
    bool modelsLoading=false,modelsLoaded=false,modelLoadFailed=false,modelPreferencesChecked=false;
    QElapsedTimer modelsFetched,modelRefreshAttempt;
    quint64 modelCatalogEpoch=0;
    QString modelProvider;
    const QString unavailableModel="所选模型已不可用，请重新选择。";
    const QString unavailableEffort="当前模型已不支持所选强度，请重新选择。";
    const QString unavailableSpeed="当前模型已不支持所选速度，请重新选择。";
    QColor messageInk;
    QHash<QString,MessageWidget*> messageItems;
    QHash<QString,QPointer<MessageWidget>> visibleReceipts;
    // The settings store owns the full durable receipts. Keep only a small
    // working set decoded across tab switches; large diffs are read on demand.
    struct CachedReceipt { QByteArray bytes; QJsonObject receipt; };
    mutable QCache<QString,CachedReceipt> receiptCache{1024*1024};
    struct PendingPreview { QString revised; QJsonObject context,request; QJsonArray patches; };
    // Release old previews under a fixed memory budget. Never persist draft
    // manuscripts just to restore the Review button after switching tabs.
    QCache<QString,PendingPreview> pendingPreviews{8*1024*1024};
    QHash<QString,TurnActivity*> turnActivities;
    QHash<QString,QString> drafts;
    QJsonObject liveContext,reviewContext,editRequest;
    QString threadId,title,historyCursor,listCursor,reviewCode,lastError;
    QString shownEditFile,lastEditDetail;
    QJsonArray reviewPatches,shownHunks;
    QSet<int> expandedDiffHunks;
    QPointer<MessageWidget> reviewingMessage;
    bool shownApplied=false,lastEditFailed=false;
    QString documentKey, newProjectId, newProjectName, newProjectCwd;
    QJsonObject pinnedSelection;
    QString draftSlot;
    int activeTab=0;
    QHash<QString,QString> tabResults;
    struct BackgroundTurn {
        QString thread,turn,document,token;
        QJsonObject context,request;
        bool desktop=false,cancelled=false;
        QString clientId,awaiting;
        QHash<QString,QString> partials;
        EditOrigin origin;
        QSet<QByteArray> priorPlans;
        QString terminal;
    };
    EditOrigin editOrigin;
    QSharedPointer<EditOrigin> awaitingSteerOrigin;
    QHash<QString,BackgroundTurn> backgroundTurns;
    QHash<QString,BackgroundTurn> unconfirmedEdits;
    QTimer deliveryTimer;
    int deliveryChecks=0;
    QHash<QString,BackgroundTurn> deferredEdits;
    QStringList deferredOrder;
    QSet<QString> writingThreads;
    QQueue<std::function<void()>> editTransactions;
    bool writing=false,drainScheduled=false;
    using ParkedEdit=QSharedPointer<BackgroundTurn>;
    QString displayedThread,historyRevision,latestHistoryTurn;
    QString activeTurnId,activeClientId,editorEditToken,editCompletedTurn;
    MessageWidget *pendingUser=nullptr;
    enum class ReplyPhase { Idle, Preparing, Sending, Generating, Applying, Stopped };
    ReplyPhase replyPhase=ReplyPhase::Idle;
    bool ready=false,connecting=false,busy=false,loadingHistory=false,stickToBottom=true,scrolling=false,cancelRequested=false,quitting=false;
    bool refreshingHistory=false,preservingHistoryScroll=false,tailScrollPending=false,otherTurnRunning=false;
    bool desktopQueueTurn=false;
    QJsonArray followUps;
    QStringList draftImages;
    QSet<QString> unsubmittedImages;
    bool desktopSteers=true;
    static constexpr int maximumImages=10,maximumImageSide=3072;
    static constexpr qint64 maximumImageBytes=20*1024*1024;
    bool followUpPending=false,queuePaused=false;
    quint64 conversationView=0;
    int hostCounter=0,messageCounter=0;
    QString hostRequestId;
    std::function<void(const QJsonObject&)> hostCallback;

    SidebarController(QMainWindow *parent,const QJsonObject &settings):QObject(parent),window(parent),config(settings){
        setObjectName("codexSidebarController");
        QString state=config.value("stateDirectory").toString(config.value("applicationRoot").toString()+"/state");
        QDir().mkpath(state);preferences=new QSettings(state+"/sidebar.ini",QSettings::IniFormat,this);
        threadId=preferences->value("conversation/id").toString();title=preferences->value("conversation/title").toString();
        attachContext=preferences->value("context/enabled",true).toBool();
        composerCollapsed=preferences->value("composer/collapsed",false).toBool();
        modelId=preferences->value("composer/model").toString();
        modelName=preferences->value("composer/modelName").toString();
        effortId=preferences->value("composer/effort").toString();
        const auto legacySpeed=preferences->value("composer/serviceTier").toString();
        serviceTier=preferences->value("composer/speedOverride",legacySpeed=="default"?QString():legacySpeed).toString();
        const int storedSize=preferences->value("display/chatFontSize",16).toInt();
        if(storedSize==14 || storedSize==18)chatFontSize=storedSize;
        backend=new BackendBridge(config,this);
        auto *hidden=new QMenu(window);hidden->setObjectName("codexSidebarBridge");
        auto *editorBridge=new EditorBridgeAction("Codex internal context",hidden);
        channel=registerAction(hidden,"context",editorBridge);
        editorBuild=new SidebarBuild(window,editorBridge,this);
        editorBuild->prepareBridge=[this]{
            if(hostCallback || runningHostMacro)return false;
            // requestHost runs the macro synchronously. If unavailable the
            // normal build failure receipt remains actionable.
            requestHost("bindBuild",{},[](const QJsonObject &){});
            return true;
        };
        editorBuild->retainsEdit=[this](const QString &key,const QString &source){
            const auto receipt=readEditReceipt(key);
            if(receipt.value("state")!="saved" || fileKey(receipt.value("file").toString())!=fileKey(source))return false;
            return retainsSourceEdit(receipt,diskTex(source)) && retainsProjectAssets(receipt);
        };
        connect(editorBuild,&SidebarBuild::updated,this,&SidebarController::updateBuildReceipts);
        toggle=registerAction(hidden,"toggle",new QAction("TeX Assistant",hidden));
        toggle->setObjectName("codexSidebarBridge/toggle");
        toggle->setCheckable(true);
        toggle->setToolTip("展开或收起 TeX Assistant 侧栏\n右键更换图标");
        refreshToolbarIcon();
        if(channel)connect(channel,&QAction::changed,this,[this]{hostResponse();});
        if(config.value("testMode").toBool()){
            testAction=registerAction(hidden,"test",new QAction("Codex test control",hidden));
            connect(testAction,&QAction::triggered,this,[this]{testControl();});
        }
        dock=new QDockWidget("TeX Assistant",window);dock->setObjectName("codexSidebarDock");
        dock->setAllowedAreas(Qt::RightDockWidgetArea);dock->setFeatures(QDockWidget::DockWidgetClosable);
        QFont interfaceFont=window->font();
        interfaceFont.setFamilies({"Segoe UI","Microsoft YaHei UI"});
        interfaceFont.setPixelSize(14);
        dock->setFont(interfaceFont);
        buildHeader();
        const int preferredWidth=qBound(320,preferences->value("panel/width",420).toInt(),1000);
        auto *root=new QWidget(dock);root->setObjectName("codexSidebarRoot");root->setMinimumWidth(320);
        auto *outer=new QVBoxLayout(root);outer->setContentsMargins(0,0,0,0);
        pages=new QStackedWidget(root);outer->addWidget(pages,1);
        auto *chat=new QWidget(pages);auto *chatLayout=new QVBoxLayout(chat);chatLayout->setContentsMargins(0,0,0,0);chatLayout->setSpacing(0);
        scroll=new QScrollArea(chat);scroll->setObjectName("codexChatScroll");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        messageBody=new QWidget(scroll);messageBody->setObjectName("codexMessageBody");
        auto *column=new QWidget(messageBody);
        auto *readingLayout=new QVBoxLayout(messageBody);
        readingLayout->setContentsMargins(0,0,0,0);
        readingLayout->addLayout(centeredColumn(column));
        messageLayout=new QVBoxLayout(column);messageLayout->setContentsMargins(14,14,14,12);messageLayout->setSpacing(12);
        olderButton=new QPushButton("加载更早的消息",messageBody);olderButton->setObjectName("codexOlderButton");
        olderButton->hide();messageLayout->addWidget(olderButton,0,Qt::AlignHCenter);
        welcome=buildWelcome();
        messageLayout->addWidget(welcome);messageLayout->addStretch();scroll->setWidget(messageBody);chatLayout->addWidget(scroll,1);
        setupScrollNavigation();
        chatLayout->addWidget(jumpLatest,0,Qt::AlignHCenter);
        chatLayout->addLayout(centeredColumn(buildComposer(chat)));
        pages->addWidget(chat);
        auto *reviewPage=new QWidget(pages);auto *reviewLayout=new QVBoxLayout(reviewPage);reviewLayout->setContentsMargins(13,12,13,12);
        reviewTitle=new QLabel("修改预览",reviewPage);
        reviewTitle->setObjectName("codexDiffTitle");reviewTitle->setTextFormat(Qt::PlainText);
        reviewTitle->setWordWrap(true);reviewTitle->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        reviewLayout->addWidget(reviewTitle);
        diffLocation=new QComboBox(reviewPage);
        diffLocation->setAccessibleName("选择查看的修改处");
        diffLocation->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        reviewLayout->addWidget(diffLocation);
        diffProblem=new QLabel(reviewPage);diffProblem->setObjectName("codexEditProblem");
        diffProblem->setWordWrap(true);diffProblem->setTextFormat(Qt::PlainText);
        styleState(diffProblem,"problem",true);diffProblem->hide();reviewLayout->addWidget(diffProblem);
        diffView=new QTextBrowser(reviewPage);
        diffView->setObjectName("codexDiffView");
        diffView->setFrameShape(QFrame::NoFrame);
        diffView->setOpenLinks(false);
        diffView->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        diffView->setAccessibleName("按源码位置显示修改前和修改后");
        reviewLayout->addWidget(diffView,1);
        connect(diffView,&QTextBrowser::anchorClicked,this,[this](const QUrl &link){
            bool ok=false;const int index=link.path().toInt(&ok);
            if(!ok || index<0 || index>=shownHunks.size())return;
            if(link.scheme()=="codex-locate")locateEdit(shownEditFile,shownHunks.at(index).toObject(),shownApplied);
            else if(link.scheme()=="codex-expand"){
                if(!expandedDiffHunks.remove(index))expandedDiffHunks.insert(index);
                renderShownEdit();
                diffLocation->setCurrentIndex(index);
                diffView->scrollToAnchor(QString("change-%1").arg(index));
            }
        });
        connect(diffLocation,&QComboBox::activated,this,[this](int index){
            diffView->scrollToAnchor(QString("change-%1").arg(index));
        });
        connect(&editSaveWatcher,&QFileSystemWatcher::fileChanged,this,[this](const QString &file){
            // Native undo followed by an atomic file save can replace the
            // watched inode. Recheck after the rename and renew the watch.
            QTimer::singleShot(120,this,[this,file]{
                checkSavedReceipts(file);
                refreshSavedProjectEdits(file);
                watchMixedSource(file);
            });
        });
        connect(window,SIGNAL(infoFileSaved(QString,int)),this,SLOT(editorSaved(QString)));
        auto *reviewButtons=new QHBoxLayout;auto *cancel=new QPushButton("返回对话",reviewPage);applyButton=new QPushButton("应用到当前文稿",reviewPage);
        reviewButtons->addWidget(cancel);reviewButtons->addStretch();reviewButtons->addWidget(applyButton);reviewLayout->addLayout(reviewButtons);pages->addWidget(reviewPage);
        dock->setWidget(root);window->addDockWidget(Qt::RightDockWidgetArea,dock);dock->hide();
        auto *toolbar=new QToolBar("TeX Assistant",window);
        toolbar->setObjectName("codexTopToolbar");
        toolbar->setAllowedAreas(Qt::TopToolBarArea);
        toolbar->setMovable(false);
        toolbar->setFloatable(false);
        toolbar->setIconSize(QSize(toolbarIconSize,toolbarIconSize));
        toolbar->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        auto *space=new QWidget(toolbar);
        space->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
        toolbar->addWidget(space);
        toolbar->addAction(toggle);
        window->addToolBar(Qt::TopToolBarArea,toolbar);
        setupToolbarIconMenu(toolbar);
        applyAppearance();
        connect(toggle,&QAction::triggered,this,[this](bool visible){dock->setVisible(visible);preferences->setValue("panel/visible",visible);});
        connect(dock,&QDockWidget::visibilityChanged,this,[this](bool visible){
            toggle->setChecked(visible);
            if(visible){
                lastReconnect.invalidate();
                watchMacroActions();
                sourceFallbackTimer.start();historyTimer.start();refreshEditorWatch(true);ensureConnection();
                refreshFollowUpPreference();
                QTimer::singleShot(0,this,&SidebarController::updateComposerHeightLimit);
            }else{
                reconnectTimer.stop();
                sourceFallbackTimer.stop();selectionTimer.stop();historyTimer.stop();closeSelectionPreview();
                if(historyDialog)historyDialog->hide();
                stopIfHidden();
            }
            diagnostic();
        });
        connect(newButton,&QToolButton::clicked,this,&SidebarController::chooseNewProject);
        connect(historyButton,&QToolButton::clicked,this,&SidebarController::toggleHistory);
        threadPicker->onActivate=[this](int index){
            if(index==activeTab)toggleHistory();
            else activateTab(index);
        };
        threadPicker->onClose=[this](int index){closeTab(index);};
        threadPicker->onReopen=[this]{reopenTab();};
        searchTimer.setSingleShot(true);
        searchTimer.setInterval(250);
        connect(&searchTimer,&QTimer::timeout,this,[this]{loadThreads();});
        connect(olderButton,&QPushButton::clicked,this,[this]{readHistory(true);});
        connect(attachButton,&QPushButton::clicked,this,&SidebarController::activateDocument);
        connect(detachButton,&QToolButton::clicked,this,[this]{setAttachment(false);});
        connect(selectionButton,&QPushButton::clicked,this,&SidebarController::activateSelection);
        connect(clearSelectionButton,&QToolButton::clicked,this,[this]{
            selectionDismissed=true;
            pinnedSelection={};
            closeSelectionPreview();showSourceState();diagnostic();
        });
        connect(composer,&Composer::submit,this,&SidebarController::submitComposer);
        connect(composer,&Composer::imagePasted,this,&SidebarController::pasteImages);
        draftSaveTimer.setSingleShot(true);
        draftSaveTimer.setInterval(750);
        draftSaveTimer.setTimerType(Qt::PreciseTimer);
        // A keystroke restarts the idle timer, never the checkpoint clock.
        // Reserve 500 ms of the two-second budget for event dispatch and disk I/O.
        draftCheckpointTimer.setInterval(draftCheckpointMs);
        draftCheckpointTimer.setTimerType(Qt::PreciseTimer);
        const auto flushDraft=[this]{
            saveDraft();
            preferences->sync();
        };
        connect(&draftSaveTimer,&QTimer::timeout,this,flushDraft);
        connect(&draftCheckpointTimer,&QTimer::timeout,this,[this]{
            // An active idle timer means new text has not yet reached disk.
            if(!draftSaveTimer.isActive()){draftCheckpointTimer.stop();return;}
            draftSaveTimer.stop();
            writeDraft();
            preferences->sync();
        });
        connect(composer,&QPlainTextEdit::textChanged,this,[this,flushDraft]{
            const int length=composer->document()->characterCount();
            const bool bulkInsert=length-composerCharacters>=8;
            composerCharacters=length;
            if(!quitting && !loadingDraft){
                // A backlog can deliver a new edit before a due timer. Check the
                // oldest change in this batch without writing on every input.
                if(!draftSaveTimer.isActive())draftDirtyAge.start();
                if(bulkInsert || draftDirtyAge.elapsed()>=draftCheckpointMs)flushDraft();
                else{
                    draftSaveTimer.start();
                    if(!draftCheckpointTimer.isActive())draftCheckpointTimer.start();
                }
            }
            updateControls();
        });
        connect(sendButton,&QToolButton::clicked,this,[this]{if(sendShowsStop)interrupt();else submitComposer();});
        connect(cancel,&QPushButton::clicked,this,[this]{pages->setCurrentIndex(0);clearShownEdit();});
        connect(applyButton,&QPushButton::clicked,this,[this]{apply();});
        connect(backend,&BackendBridge::eventReceived,this,[this](const QJsonObject &event){handleEvent(event);});
        connect(backend,&BackendBridge::closed,this,[this](bool normal){
            clearInputRequests();
            const bool wasBusy=busy;
            ready=false;connecting=false;loadingHistory=false;otherTurnRunning=false;
            if(!normal && !quitting){
                if(wasBusy && replyPhase==ReplyPhase::Generating && !activeClientId.isEmpty())
                    recordBackgroundDelivery(currentTurn(),activeClientId,false);
                for(const auto &turn:std::as_const(backgroundTurns))
                    if(!turn.clientId.isEmpty())recordBackgroundDelivery(turn,turn.clientId,false);
            }
            busy=false;
            awaitingSteerOrigin.reset();
            modelProvider.clear();
            invalidateModelCatalog();
            if(!normal && !followUps.isEmpty())queuePaused=true;
            editorEditToken.clear();editCompletedTurn.clear();updateModelButton();
            activeTurnId.clear();activeClientId.clear();cancelRequested=false;backgroundTurns.clear();
            startingSlots.clear();returnWaitingTasks();
            if(wasBusy)replyPhase=ReplyPhase::Idle;
            if(!normal && !quitting){
                saveDraft();preferences->sync();
                if(wasBusy || lastError.isEmpty())setStatus("Codex 连接中断。草稿已保留，请查看本轮对话状态。",true);
                scheduleReconnect();
            }
            updateControls();if(normal && dock->isVisible() && !quitting)ensureConnection();diagnostic();
        });
        reconnectTimer.setSingleShot(true);
        connect(&reconnectTimer,&QTimer::timeout,this,&SidebarController::ensureConnection);
        // Editor and cursor events drive normal updates. Poll slowly for changes the host does not signal.
        sourceFallbackTimer.setInterval(15000);
        connect(&sourceFallbackTimer,&QTimer::timeout,this,[this]{
            watchMacroActions();
            refreshEditorWatch(true);
        });
        selectionTimer.setSingleShot(true);
        selectionTimer.setInterval(40);
        connect(&selectionTimer,&QTimer::timeout,this,&SidebarController::readSourceState);
        connect(window,&QWidget::windowTitleChanged,this,[this]{refreshEditorWatch();});
        connect(qApp,&QApplication::focusChanged,this,[this](QWidget*,QWidget *now){
            if(now && now->window()==window)refreshEditorWatch();
        });
        window->installEventFilter(this);
        historyTimer.setInterval(3000);
        deliveryTimer.setSingleShot(true);
        connect(&deliveryTimer,&QTimer::timeout,this,[this]{
            if(!pendingUser && !busy && !outgoing.isEmpty() && dock->isVisible())checkOutgoingHistory();
        });
        connect(&historyTimer,&QTimer::timeout,this,&SidebarController::refreshHistory);
        connect(qApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState state){
            if(state==Qt::ApplicationActive){refreshHistory();refreshFollowUpPreference();}
        });
        connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{
            quitting=true;
            returnWaitingTasks();
            sourceFallbackTimer.stop();
            selectionTimer.stop();
            reconnectTimer.stop();
#if defined(Q_OS_WIN) && QT_CONFIG(accessibility)
            // A late PDF outline reset can reach Qt's accessibility cache during shutdown.
            QAccessible::setActive(false);
            if(config.value("testMode").toBool())
                writeJson(config.value("shutdownDiagnosticFile").toString(),{{"accessibilityActive",QAccessible::isActive()}});
#endif
            saveDraft();preferences->sync();backend->stop();
        });
        loadTabBinding();
        loadFollowUps();populatePicker();loadDraft();
        showSourceState();updateModelButton();updateComposerPresentation();hideOldEntries();
        window->resizeDocks({dock},{preferredWidth},Qt::Horizontal);dock->installEventFilter(this);
        pages->installEventFilter(this);
        connect(pages,&QStackedWidget::currentChanged,this,[this]{updateComposerHeightLimit();});
        diagnostic();
        if(preferences->value("panel/visible",false).toBool())QTimer::singleShot(0,this,[this]{toggle->setChecked(true);dock->show();});
    }
    QString toolbarIconPath() const {
        return QFileInfo(preferences->fileName()).dir().filePath("toolbar-icon.png");
    }
    void refreshToolbarIcon(){
        QImage image(toolbarIconPath());
        if(image.isNull())image.load(":/codex-sidebar/toolbar-default.png");
        const auto icon=circularToolbarIcon(image);
        toggle->setIcon(icon.isNull()?makeIcon():icon);
    }
    void setupToolbarIconMenu(QToolBar *toolbar){
        toolbarButton=qobject_cast<QToolButton*>(toolbar->widgetForAction(toggle));
        if(!toolbarButton)return;
        toolbarButton->setObjectName("codexSidebarButton");
        toolbarButton->setAccessibleName("TeX Assistant 侧栏");
        toolbarButton->setStyleSheet(
            "QToolButton#codexSidebarButton { background: transparent; border: 1px solid transparent; border-radius: 7px; }"
            "QToolButton#codexSidebarButton:hover { background: palette(button); }"
            "QToolButton#codexSidebarButton:checked { background: palette(window); border-color: palette(midlight); }"
            "QToolButton#codexSidebarButton:focus { border-color: palette(mid); }");
        toolbarButton->setContextMenuPolicy(Qt::CustomContextMenu);
        toolbarIconMenu=new QMenu(toolbarButton);
        auto *choose=toolbarIconMenu->addAction("更换图标…");
        auto *restore=toolbarIconMenu->addAction("恢复默认图标");
        connect(choose,&QAction::triggered,this,&SidebarController::chooseToolbarIcon);
        connect(restore,&QAction::triggered,this,&SidebarController::restoreToolbarIcon);
        connect(toolbarIconMenu,&QMenu::aboutToShow,this,[this,restore]{
            restore->setEnabled(QFileInfo::exists(toolbarIconPath()));
        });
        connect(toolbarButton,&QWidget::customContextMenuRequested,this,[this](const QPoint &point){
            toolbarIconMenu->popup(toolbarButton->mapToGlobal(point));
        });
    }
    void chooseToolbarIcon(){
        auto *picker=new QFileDialog(window);
        picker->setObjectName("codexToolbarIconPicker");
        picker->setAttribute(Qt::WA_DeleteOnClose);
        if(config.value("testMode").toBool())picker->setOption(QFileDialog::DontUseNativeDialog);
        picker->setWindowTitle("选择 Codex 图标");
        picker->setDirectory(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
        picker->setFileMode(QFileDialog::ExistingFile);
        picker->setNameFilters({"图片 (*.png *.jpg *.jpeg *.bmp *.ico *.gif)","所有文件 (*)"});
        connect(picker,&QDialog::accepted,this,[this,picker]{
            const auto files=picker->selectedFiles();
            if(!files.isEmpty())importToolbarIcon(files.constFirst());
        });
        static_cast<QDialog*>(picker)->open();
    }
    void importToolbarIcon(const QString &path){
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const auto dimensions=reader.size();
        if(qMax(dimensions.width(),dimensions.height())>1024)
            reader.setScaledSize(dimensions.scaled(1024,1024,Qt::KeepAspectRatio));
        const auto image=reader.read();
        if(image.isNull()){
            QMessageBox::warning(window,"无法读取图片","请选择可打开的 PNG、JPG 或其他图片。");
            return;
        }
        const auto square=image.copy(centeredSquare(image)).scaled(192,192,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        QSaveFile file(toolbarIconPath());
        if(!file.open(QIODevice::WriteOnly) || !square.save(&file,"PNG") || !file.commit()){
            QMessageBox::warning(window,"无法保存图标","请检查 TeX Assistant 配置目录是否可写。");
            return;
        }
        toggle->setIcon(circularToolbarIcon(square));
        diagnostic();
    }
    void restoreToolbarIcon(){
        const auto file=toolbarIconPath();
        if(QFileInfo::exists(file) && !QFile::remove(file)){
            QMessageBox::warning(window,"无法恢复图标","请检查 TeX Assistant 配置目录是否可写。");
            return;
        }
        refreshToolbarIcon();
    }
    static QJsonObject readObject(const QString &path){
        QFile file(path);
        return file.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(file.readAll()).object():QJsonObject{};
    }
    static bool runningUpdater(const QJsonObject &update){
#ifdef Q_OS_WIN
        const auto pid=update.value("updaterPid").toInteger();
        if(pid<=0 || pid>MAXDWORD)return false;
        const auto process=OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));
        if(!process)return false;
        bool running=WaitForSingleObject(process,0)==WAIT_TIMEOUT;
        const auto stamp=update.value("updaterStarted").toString();
        if(running && !stamp.isEmpty()){
            FILETIME created,exited,kernel,user;
            running=GetProcessTimes(process,&created,&exited,&kernel,&user) &&
                    QString::number((quint64(created.dwHighDateTime)<<32)|created.dwLowDateTime)==stamp;
        }
        CloseHandle(process);
        return running;
#else
        return false;
#endif
    }
    void refreshUpdateStatus(){
        const QDir root(config.value("applicationRoot").toString());
        const auto current=QDir::fromNativeSeparators(QCoreApplication::applicationFilePath());
        const auto matchesApp=[&](const QJsonObject &record){
            return QDir::fromNativeSeparators(record.value("texstudio").toString()).compare(current,Qt::CaseInsensitive)==0;
        };
        const auto dll=QDir(QCoreApplication::applicationDirPath()).filePath("styles/codexsidebar.dll");
        const auto plugin=QPluginLoader(dll).metaData().value("MetaData").toObject();
        const auto diskVersion=plugin.value("version").toString();
        installedVersionAction->setText("已安装版  "+(diskVersion.isEmpty()
            ?(QFileInfo::exists(dll)?QString("旧版，文件未标注版本"):QString("未找到安装文件")):diskVersion));
        pendingVersionAction->setText("待安装版  无");
        updateStatusAction->setText("更新状态：无待安装更新");
        updateStatusAction->setToolTip({});
        updateRetryAction->setVisible(false);
        const auto update=readObject(root.filePath("state/update-status.json"));
        if(!matchesApp(update))return;
        const auto state=update.value("status").toString();
        const bool waiting=state=="waitingForNormalExit" || state=="preparing";
        if(state!="failed" && !waiting)return;
        const auto version=update.value("pendingVersion").toString();
        pendingVersionAction->setText("待安装版  "+(version.isEmpty()?QString("旧更新记录，版本未标注"):version));
        if(waiting && runningUpdater(update)){
            updateStatusAction->setText(state=="waitingForNormalExit"?
                "更新状态：等待退出 TeXstudio":"更新状态：正在安装");
            return;
        }
        const QString detail=waiting?"更新程序已退出，安装未完成。":
            update.value("detail").toString("旧更新记录未保存失败原因。");
        updateStatusAction->setText((waiting?QString("更新中断  "):QString("更新失败  "))+
            displayMenu->fontMetrics().elidedText(detail,Qt::ElideRight,290));
        updateStatusAction->setToolTip(detail);
        updateRetryAction->setVisible(!update.value("candidate").toString().isEmpty() &&
                                      !update.value("acceptance").toString().isEmpty());
    }
    void retryUpdate(){
        const auto script=QDir(config.value("applicationRoot").toString()).filePath("tools/update_dll.py");
        const auto python=config.value("python").toString();
        const auto quiet=QFileInfo(python).dir().filePath("pythonw.exe");
        QProcess updater;
        updater.setProgram(QFileInfo::exists(quiet)?quiet:python);
        updater.setArguments({"-B",script,"--retry"});
#ifdef Q_OS_WIN
        updater.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){
            args->startupInfo->dwFlags|=STARTF_USESHOWWINDOW;
            args->startupInfo->wShowWindow=SW_HIDE;
        });
#endif
        if(!QFileInfo::exists(script) || !updater.startDetached()){
            QMessageBox::warning(window,"无法重试更新","无法启动本机更新程序，请核对安装目录和 Python 路径。");
            return;
        }
        updateStatusAction->setText("更新状态：正在启动更新程序");
        updateRetryAction->setVisible(false);
    }
    #include "history_navigation.inc"
    #include "tab_state.inc"
    #include "task_slots.inc"
    #include "selection_context.inc"
    #include "parallel_edits.inc"
    #include "project_edits.inc"
    #include "user_questions.inc"
    #include "license_info.inc"

    void buildHeader(){
        auto *header=new QFrame(dock);
        header->setObjectName("codexHeader");
        auto *row=new QHBoxLayout(header);
        row->setContentsMargins(8,5,8,5);
        row->setSpacing(3);

        newButton=new QToolButton(header);
        newButton->setObjectName("codexNewChat");
        newButton->setFixedSize(28,30);
        newButton->setIconSize(QSize(18,18));
        newButton->setToolTip("新对话");
        newButton->setAccessibleName("新对话");

        threadPicker=new ConversationTabs(header);
        threadPicker->setObjectName("codexThreadTitle");
        threadPicker->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        threadPicker->setMinimumWidth(0);
        threadPicker->setFixedHeight(32);
        threadPicker->setAccessibleName("文稿对话标签");
        historyButton=new QToolButton(header);
        historyButton->setObjectName("codexHistoryMenu");
        historyButton->setFixedSize(24,30);
        historyButton->setIconSize(QSize(18,18));
        historyButton->setToolTip("打开对话列表");
        historyButton->setAccessibleName("打开对话列表");
        displayButton=new QToolButton(header);
        displayButton->setObjectName("codexDisplayMenu");
        displayButton->setText("Aa");
        displayButton->setFixedSize(28,30);
        displayButton->setAccessibleName("显示设置");
        displayButton->setToolTip("字号、查找、开源许可与更新");
        displayMenu=new QMenu(displayButton);
        displayMenu->addAction("聊天与输入框字号")->setEnabled(false);
        auto *fontOptions=new QActionGroup(displayMenu);
        for(const int size:{14,16,18}){
            auto *option=displayMenu->addAction(QString("%1 px").arg(size));
            option->setData(size);
            option->setCheckable(true);
            option->setChecked(size==chatFontSize);
            fontOptions->addAction(option);
            connect(option,&QAction::triggered,this,[this,size]{setChatFontSize(size);});
        }
        displayMenu->addSeparator();
        displayMenu->addAction("查找当前对话\tCtrl+F",this,&SidebarController::openChatSearch);
        displayMenu->addAction("上一条提问",this,[this]{jumpQuestion(-1);})->setObjectName("codexPreviousQuestion");
        displayMenu->addAction("下一条提问",this,[this]{jumpQuestion(1);})->setObjectName("codexNextQuestion");
        displayMenu->addSeparator();
        displayMenu->addAction("开源许可与源码…",this,[this]{showLicenseDialog();});
        auto *updates=displayMenu->addMenu("关于与更新");
        updates->setToolTipsVisible(true);
        updates->addAction(QString("当前加载版  %1").arg(sidebarVersion))->setEnabled(false);
        installedVersionAction=updates->addAction(QString());
        installedVersionAction->setEnabled(false);
        pendingVersionAction=updates->addAction(QString());
        pendingVersionAction->setEnabled(false);
        updateStatusAction=updates->addAction(QString());
        updateStatusAction->setEnabled(false);
        updateRetryAction=updates->addAction("重试安装");
        updateRetryAction->setVisible(false);
        connect(updateRetryAction,&QAction::triggered,this,&SidebarController::retryUpdate);
        connect(displayButton,&QToolButton::clicked,this,[this]{
            refreshUpdateStatus();
            const int offset=displayButton->width()-displayMenu->sizeHint().width();
            displayMenu->popup(displayButton->mapToGlobal(QPoint(offset,displayButton->height())));
        });
        row->addWidget(newButton);
        row->addWidget(threadPicker,1);
        row->addWidget(historyButton);
        desktopOpenButton=new QToolButton(header);
        desktopOpenButton->setObjectName("codexDisplayMenu");
        desktopOpenButton->setIconSize(QSize(16,16));
        desktopOpenButton->setFixedSize(26,30);
        desktopOpenButton->setToolTip("在 Codex 桌面端打开同一对话");
        desktopOpenButton->setAccessibleName("在 Codex 桌面端打开对话");
        connect(desktopOpenButton,&QToolButton::clicked,this,&SidebarController::openInDesktop);
        row->addWidget(desktopOpenButton);
        row->addWidget(displayButton);
        dock->setTitleBarWidget(header);
    }
    QWidget *buildWelcome(){
        auto *panel=new QWidget(messageBody);
        auto *layout=new QVBoxLayout(panel);
        layout->setContentsMargins(10,23,10,10);
        layout->setSpacing(8);
        auto *mark=new QLabel(panel);
        mark->setPixmap(makeIcon().pixmap(QSize(28,28)));
        mark->setAlignment(Qt::AlignCenter);
        auto *heading=new QLabel("和 Codex 一起写论文",panel);
        heading->setObjectName("codexWelcomeTitle");
        heading->setAlignment(Qt::AlignCenter);
        auto *hint=new QLabel("直接提问，或选中原文讨论细节。",panel);
        hint->setObjectName("codexWelcomeHint");
        hint->setAlignment(Qt::AlignCenter);
        hint->setWordWrap(true);
        layout->addWidget(mark);
        layout->addWidget(heading);
        layout->addWidget(hint);
        auto *open=new QPushButton("选择已有对话",panel);
        open->setObjectName("codexOlderButton");
        connect(open,&QPushButton::clicked,this,&SidebarController::toggleHistory);
        layout->addWidget(open,0,Qt::AlignHCenter);
        return panel;
    }
    static QHBoxLayout *centeredColumn(QWidget *column){
        column->setMaximumWidth(790);
        auto *row=new QHBoxLayout;
        row->setContentsMargins(0,0,0,0);
        row->setSpacing(0);
        row->addStretch(1);row->addWidget(column,1000);row->addStretch(1);
        return row;
    }
    static QFrame *attachmentRow(QWidget *parent,QPushButton *&label,QToolButton *&remove,const QString &removeText){
        auto *frame=new QFrame(parent);
        frame->setObjectName("codexSourceRow");
        auto *layout=new QHBoxLayout(frame);
        layout->setContentsMargins(2,0,2,0);
        layout->setSpacing(1);
        label=new CenteredAttachmentButton(frame);
        label->setObjectName("codexAttachment");
        label->setFlat(true);
        label->setIconSize(QSize(16,16));
        label->setFixedHeight(25);
        label->setMinimumWidth(0);
        label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        remove=new QToolButton(frame);
        remove->setObjectName("codexAttachmentClear");
        remove->setFixedSize(23,23);
        remove->setIconSize(QSize(17,17));
        remove->setToolTip(removeText);
        remove->setAccessibleName(removeText);
        layout->addWidget(label,1);
        layout->addWidget(remove);
        return frame;
    }
    QWidget *buildComposer(QWidget *chat){
        composerBottom=new QWidget(chat);
        auto *bottomLayout=new QVBoxLayout(composerBottom);
        bottomLayout->setContentsMargins(10,4,10,10);
        bottomLayout->setSpacing(4);
        buildQuestionCard();
        bottomLayout->addWidget(questionCard);
        queueButton=new QToolButton(composerBottom);
        queueButton->setObjectName("codexQueueMenu");
        queueButton->setToolTip("查看和调整待发送的消息");
        queueMenu=new QMenu(queueButton);
        bottomLayout->addWidget(queueButton,0,Qt::AlignLeft);
        queueButton->hide();
        connect(queueButton,&QToolButton::clicked,this,&SidebarController::openFollowUps);
        composeFrame=new QFrame(composerBottom);
        composeFrame->setObjectName("codexComposeFrame");
        auto *layout=new QVBoxLayout(composeFrame);
        layout->setContentsMargins(9,2,9,7);
        layout->setSpacing(4);

        composerBody=new QWidget(composeFrame);
        auto *bodyLayout=new QVBoxLayout(composerBody);
        bodyLayout->setContentsMargins(0,0,0,0);
        bodyLayout->setSpacing(4);
        composerGrip=new ComposerGrip(composerBody);
        bodyLayout->addWidget(composerGrip);
        attachmentLayout=new QBoxLayout(QBoxLayout::TopToBottom);
        attachmentLayout->setSpacing(4);
        documentRow=attachmentRow(composerBody,attachButton,detachButton,"移除文稿附件");
        attachmentLayout->addWidget(documentRow);
        selectionRow=attachmentRow(composerBody,selectionButton,clearSelectionButton,"仅移除选区附件");
        selectionRow->setProperty("selected",true);
        selectionRow->hide();
        attachmentLayout->addWidget(selectionRow);
        bodyLayout->addLayout(attachmentLayout);

        previewFrame=new QFrame(composerBody);
        previewFrame->setObjectName("codexSelectionPreview");
        auto *previewLayout=new QVBoxLayout(previewFrame);
        previewLayout->setContentsMargins(8,5,8,5);
        previewLayout->setSpacing(3);
        selectionPreview=new QPlainTextEdit(previewFrame);
        selectionPreview->setObjectName("codexSelectionText");
        selectionPreview->setReadOnly(true);
        selectionPreview->setTabChangesFocus(true);
        selectionPreview->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        selectionPreview->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        selectionPreview->setAccessibleName("TeX 选区原文");
        selectionPreview->setFixedHeight(64);
        previewNote=new QLabel(previewFrame);
        previewNote->setObjectName("codexPreviewNote");
        previewNote->setWordWrap(true);
        previewLayout->addWidget(selectionPreview);
        previewLayout->addWidget(previewNote);
        previewFrame->hide();
        bodyLayout->addWidget(previewFrame);

        imageRow=new QWidget(composerBody);
        imageGrid=new QGridLayout(imageRow);
        imageGrid->setContentsMargins(0,0,0,0);
        imageGrid->setSpacing(5);
        imageGrid->setAlignment(Qt::AlignLeft);
        bodyLayout->addWidget(imageRow);
        imageRow->hide();

        composer=new Composer(composerBody);
        composer->setObjectName("codexComposer");
        composer->setAccessibleName("输入 Codex 消息");
        composer->setToolTip("Enter 发送，Shift+Enter 换行，Ctrl+V 可粘贴图片");
        composer->setFont(chatTextFont());
        composer->document()->setDefaultFont(chatTextFont());
        composer->setManualHeight(preferences->value("composer/height",0).toInt());
        bodyLayout->addWidget(composer);
        layout->addWidget(composerBody);
        connect(composerGrip,&ComposerGrip::dragStarted,this,[this]{
            composerDragStart=composer->height();
            composerDragPreference=composer->manualHeight();
        });
        connect(composerGrip,&ComposerGrip::heightDelta,this,[this](int pixels){
            if(pixels==0){composer->setManualHeight(composerDragPreference);return;}
            composer->setManualHeight(qBound(Composer::minimumInputHeight,composerDragStart+pixels,composer->heightLimit()));
        });
        connect(composerGrip,&ComposerGrip::dragFinished,this,&SidebarController::saveComposerHeight);
        connect(composerGrip,&ComposerGrip::autoHeightRequested,this,[this]{composer->setManualHeight(0);saveComposerHeight();});

        auto *footer=new QHBoxLayout;
        footer->setSpacing(4);
        contextRing=new ContextUsageRing(composeFrame);
        modelButton=new QToolButton(composeFrame);
        modelButton->setObjectName("codexModelButton");
        modelButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        modelButton->setLayoutDirection(Qt::RightToLeft);
        modelButton->setIconSize(QSize(14,14));
        modelButton->setFixedHeight(29);
        modelButton->setMinimumWidth(0);
        modelButton->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        modelMenu=new ModelPicker(modelButton);
        connect(modelButton,&QToolButton::clicked,this,&SidebarController::openModelPicker);
        connect(modelMenu->model,&QPushButton::clicked,this,[this]{ showModelPickerPage(ModelPicker::Page::Models); });
        connect(modelMenu->speed,&QPushButton::clicked,this,&SidebarController::switchPickerSpeed);
        connect(modelMenu->reset,&QToolButton::clicked,this,&SidebarController::resetModelSelection);
        connect(modelMenu->back,&QToolButton::clicked,this,[this]{ showModelPickerPage(ModelPicker::Page::Settings); });
        connect(modelMenu->refresh,&QPushButton::clicked,this,[this]{ requestModels(true); });
        connect(modelMenu->slider,&QSlider::valueChanged,this,[this](int index){
            const auto id=pickerEfforts().value(index);
            if(!id.isEmpty())chooseEffort(id);
        });
        const auto pick=[this](QListWidgetItem *item){
            const auto id=item->data(Qt::UserRole).toString();
            if(modelMenu->page==ModelPicker::Page::Models)chooseModel(id);
            else if(modelMenu->page==ModelPicker::Page::Speeds)chooseSpeed(id);
        };
        connect(modelMenu->list,&QListWidget::itemClicked,this,pick);
        connect(modelMenu->list,&QListWidget::itemActivated,this,pick);
        status=new QLabel(composeFrame);
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        status->setObjectName("codexStatus");
        status->setAccessibleName("状态详情");
        status->hide();
        runStatus=new QLabel(composeFrame);
        runStatus->setTextFormat(Qt::PlainText);
        runStatus->setObjectName("codexRunStatus");
        sendButton=new QToolButton(composeFrame);
        sendButton->setObjectName("codexSendButton");
        sendButton->setFixedSize(32,32);
        sendButton->setIconSize(QSize(19,19));
        sendButton->setContextMenuPolicy(Qt::CustomContextMenu);
        auto *stopMenu=new QMenu(sendButton);
        stopMenu->setObjectName("codexStopReplyMenu");
        auto *stopReply=stopMenu->addAction("停止回复",this,[this,stopMenu]{
            if(stopMenu->property("threadId").toString()==threadId && stopMenu->property("turnId").toString()==controlledTurn())
                interrupt();
        });
        auto *copyFeedback=stopMenu->addAction("复制反馈文字并打开 Codex",this,[this,stopMenu]{
            const auto text=desktopFeedbackText();
            if(!text.trimmed().isEmpty() && stopMenu->property("threadId").toString()==threadId &&
               stopMenu->property("turnId").toString()==controlledTurn()){
                QApplication::clipboard()->setText(text);
                openInDesktop();
            }
        });
        copyFeedback->setObjectName("codexCopyDesktopFeedback");
        connect(sendButton,&QWidget::customContextMenuRequested,this,[this,stopMenu,stopReply,copyFeedback](const QPoint &point){
            stopReply->setVisible(generatingReply() && !sendShowsStop && !cancelRequested);
            copyFeedback->setVisible(!desktopFeedbackText().trimmed().isEmpty());
            if(stopReply->isVisible() || copyFeedback->isVisible()){
                stopMenu->setProperty("threadId",threadId);
                stopMenu->setProperty("turnId",controlledTurn());
                stopMenu->popup(sendButton->mapToGlobal(point));
                diagnostic();
            }
        });
        auto sendPolicy=sendButton->sizePolicy();
        sendPolicy.setRetainSizeWhenHidden(true);
        sendButton->setSizePolicy(sendPolicy);
        collapseButton=new QToolButton(composeFrame);
        collapseButton->setObjectName("codexCollapseComposer");
        collapseButton->setFixedSize(29,29);
        collapseButton->setIconSize(QSize(18,18));
        connect(collapseButton,&QToolButton::clicked,this,[this]{
            composerCollapsed=!composerCollapsed;
            preferences->setValue("composer/collapsed",composerCollapsed);
            if(composerCollapsed)saveDraft();
            updateComposerPresentation();
            if(!composerCollapsed)composer->setFocus();
        });
        footer->addWidget(contextRing,0,Qt::AlignVCenter);
        footer->addWidget(modelButton,0,Qt::AlignVCenter);
        footer->addStretch();
        footer->addWidget(runStatus,0,Qt::AlignVCenter);
        footer->addWidget(collapseButton,0,Qt::AlignVCenter);
        footer->addWidget(sendButton,0,Qt::AlignVCenter);
        layout->addLayout(footer);
        layout->addWidget(status);
        deliveryButton=new QPushButton("处理未确认消息",composeFrame);
        deliveryButton->setObjectName("codexOlderButton");
        deliveryButton->hide();
        connect(deliveryButton,&QPushButton::clicked,this,&SidebarController::showDeliveryActions);
        layout->addWidget(deliveryButton,0,Qt::AlignLeft);
        bottomLayout->addWidget(composeFrame);
        return composerBottom;
    }
    void saveComposerHeight(){
        preferences->setValue("composer/height",composer->manualHeight());
        diagnostic();
    }
    void updateComposerHeightLimit(){
        if(composerCollapsed || !composerBottom->isVisible() || pages->height()<80)return;
        const int fixedHeight=composerBottom->sizeHint().height()-composer->minimumHeight();
        const int messageSpace=qMin(100,pages->height()/4);
        composer->setHeightLimit(pages->height()-fixedHeight-messageSpace);
    }
    void updateComposerPresentation(){
        composerBody->setVisible(!composerCollapsed);
        collapseButton->setIcon(composerCollapsed?expandIcon:collapseIcon);
        const QString label=composerCollapsed?"展开输入框":"收起输入框";
        collapseButton->setToolTip(label);
        collapseButton->setAccessibleName(label);
        updateControls();
        updateComposerHeightLimit();
    }
    static QString effortLabel(const QString &id){
        static const QHash<QString,QString> labels={
            {"none","无"},{"minimal","最少"},{"low","低"},{"medium","中"},
            {"high","高"},{"xhigh","极高"},{"max","Max"},{"ultra","Ultra"},
        };
        return labels.value(id,id);
    }
    void updateModelButton(){
        const auto id=effectiveModel();
        if(contextModel!=id){
            if(!contextTurn.isEmpty())previousModelContextTurn=contextTurn;
            contextTurn.clear();
            contextRing->setUsage(-1,0);
            contextModel=id;
        }
        const QString name=id.isEmpty()?QString("模型"):displayModel(id);
        const auto effort=effectiveEffort();
        const auto speed=selectedServiceTier();
        const auto metrics=modelButton->fontMetrics();
        QString suffix;
        if(!effort.isEmpty())suffix+="  "+effortLabel(effort);
        if(!speed.isEmpty())suffix+="  "+metrics.elidedText(tierLabel(speed),Qt::ElideRight,62);
        const int reserved=runStatus->isHidden()?0:runStatus->sizeHint().width()+4;
        const int textWidth=qBound(64,qMin(790,dock->width())-149-reserved,340);
        const int nameWidth=textWidth-metrics.horizontalAdvance(suffix);
        const QString label=metrics.elidedText(name,Qt::ElideRight,qMax(26,nameWidth))+suffix;
        QString tooltip=name+"\n推理强度 "+(effort.isEmpty()?QString("未确认"):effortLabel(effort))
                           +"\n速度 "+(speed.isEmpty()?QString("未确认"):tierLabel(speed));
        tooltip+="\n"+modelSelectionScope();
        if(!threadId.isEmpty())tooltip+="\n桌面队列接续时由桌面端决定";
        modelButton->setText(label);
        modelButton->setToolTip(tooltip);
        modelButton->setAccessibleName(tooltip);
    }
    void setContextUsage(const QString &turn,const QJsonObject &usage){
        contextRing->setUsage(usage.value("usedTokens").toInteger(-1),usage.value("contextWindow").toInteger(0));
        contextTurn=contextRing->hasUsage()?turn:QString();
    }
    void updateHistoryContextUsage(const QJsonObject &result){
        if(!result.contains("contextUsage"))return;
        const auto usage=result.value("contextUsage").toObject();
        const auto turn=usage.value("turnId").toString();
        const auto model=usage.value("model").toString();
        if(turn.isEmpty() || turn!=result.value("latestTurn").toString() || turn==previousModelContextTurn ||
           (!effectiveModel().isEmpty() && !model.isEmpty() && effectiveModel()!=model)){
            setContextUsage({},{});
            return;
        }
        setContextUsage(turn,usage);
    }
    QJsonObject modelEntry(const QString &id)const{
        for(const auto &value:models){
            const auto entry=value.toObject();
            if(entry.value("id").toString()==id)return entry;
        }
        return {};
    }
    QString displayModel(const QString &id)const{
        const auto fallback=id==modelId && !modelName.isEmpty()?modelName:id;
        const auto name=modelEntry(id).value("name").toString(fallback);
        static const QRegularExpression canonical("^gpt-([0-9]+(?:\\.[0-9]+)?)(?:-(sol|astra|terra|mini|nano))?$",
                                                   QRegularExpression::CaseInsensitiveOption);
        auto match=canonical.match(name);
        if(!match.hasMatch())return name;
        auto variant=match.captured(2).toLower();
        if(!variant.isEmpty())variant[0]=variant[0].toUpper();
        return "GPT-"+match.captured(1)+(variant.isEmpty()?QString():" "+variant);
    }
    QString effectiveModel()const{
        if(!modelId.isEmpty())return modelId;
        const auto current=threadId.isEmpty()?configuredModel:threadModel;
        if(!current.isEmpty())return current;
        if(threadId.isEmpty()){
            for(const auto &value:models)
                if(value.toObject().value("default").toBool())return value.toObject().value("id").toString();
        }
        return {};
    }
    QString effectiveEffort()const{
        if(!effortId.isEmpty())return effortId;
        const auto model=effectiveModel();
        if(model.isEmpty())return {};
        if(!threadId.isEmpty() && model==threadModel)return threadEffort;
        if(threadId.isEmpty() && model==configuredModel && !configuredEffort.isEmpty())return configuredEffort;
        if(!modelId.isEmpty() || threadId.isEmpty())return modelEntry(model).value("defaultEffort").toString();
        return {};
    }
    QStringList pickerEfforts()const{
        QStringList ids;
        for(const auto &value:modelEntry(effectiveModel()).value("efforts").toArray())
            if(!value.toString().isEmpty())ids.append(value.toString());
        return ids;
    }
    QStringList pickerSpeeds()const{
        const auto entry=modelEntry(effectiveModel());
        if(entry.isEmpty())return {};
        QStringList ids{"default"};
        for(const auto &value:entry.value("serviceTiers").toArray()){
            const auto id=value.toObject().value("id").toString();
            if(!id.isEmpty() && !ids.contains(id))ids.append(id);
        }
        return ids;
    }
    QString tierLabel(const QString &id)const{
        const QString fallback=id=="default"?QString("标准"):id=="priority"?QString("Fast"):id;
        for(const auto &value:modelEntry(effectiveModel()).value("serviceTiers").toArray()){
            const auto entry=value.toObject();
            if(entry.value("id").toString()==id){
                const auto name=entry.value("name").toString();
                return name.isEmpty() || name==id?fallback:name;
            }
        }
        return fallback;
    }
    QString selectedServiceTier()const{
        if(!serviceTier.isEmpty())return serviceTier;
        return threadId.isEmpty()?configuredTier:threadTier;
    }
    QString modelSelectionScope()const{
        return (!modelId.isEmpty() || !effortId.isEmpty() || !serviceTier.isEmpty())
            ?QString("手动选择 · 仅当前对话"):QString("跟随 Codex");
    }
    void saveModelSelection(){
        saveTabSettings();
        refreshSpeedOptions();
        if(lastError==unavailableModel || lastError==unavailableEffort || lastError==unavailableSpeed)setStatus({});
    }
    void chooseModel(const QString &id){
        const auto selected=modelEntry(id);
        if(busy || pendingUser || selected.isEmpty())return;
        const auto previousEffort=effectiveEffort();
        const auto previousSpeed=selectedServiceTier();
        const bool changed=id!=effectiveModel();
        modelId=id;
        modelName=selected.value("name").toString();
        if(changed){
            const auto efforts=pickerEfforts();
            effortId=efforts.contains(previousEffort)?previousEffort:selected.value("defaultEffort").toString();
            const auto tiers=pickerSpeeds();
            if((!previousSpeed.isEmpty() && !tiers.contains(previousSpeed)) ||
               (previousSpeed.isEmpty() && tiers.size()==1)){
                const auto fallback=selected.value("defaultServiceTier").toString();
                serviceTier=tiers.contains(fallback)?fallback:QString("default");
            }
        }
        modelMenu->showPage(ModelPicker::Page::Settings);
        saveModelSelection();
        modelMenu->model->setFocus(Qt::OtherFocusReason);
    }
    void chooseEffort(const QString &id){
        if(busy || pendingUser || (!id.isEmpty() && !pickerEfforts().contains(id)))return;
        effortId=id;
        saveModelSelection();
    }
    void chooseSpeed(const QString &id){
        if(busy || pendingUser || !pickerSpeeds().contains(id))return;
        serviceTier=id;
        modelMenu->showPage(ModelPicker::Page::Settings);
        saveModelSelection();
        modelMenu->speed->setFocus(Qt::OtherFocusReason);
    }
    void switchPickerSpeed(){
        const auto choices=pickerSpeeds();
        const auto speed=selectedServiceTier();
        if(choices.size()==2 && choices.contains(speed)){
            chooseSpeed(choices.value(speed==choices.first()?1:0));
        }else if(choices.size()>1){
            showModelPickerPage(ModelPicker::Page::Speeds);
        }
    }
    void resetModelSelection(){
        if(busy || pendingUser)return;
        modelId.clear();modelName.clear();effortId.clear();serviceTier.clear();
        modelMenu->showPage(ModelPicker::Page::Settings);
        saveModelSelection();
        refreshFollowUpPreference();
        refreshHistory();
    }
    void showModelPickerPage(ModelPicker::Page page){
        modelMenu->showPage(page);
        populateModels();
        if(page==ModelPicker::Page::Settings)modelMenu->model->setFocus(Qt::OtherFocusReason);
        else modelMenu->list->setFocus(Qt::OtherFocusReason);
    }
    void openModelPicker(){
        if(modelMenu->isVisible()){
            modelMenu->hide();
            return;
        }
        requestModels();
        modelMenu->showPage(ModelPicker::Page::Settings);
        populateModels();
        modelMenu->show();
        modelMenu->fitAbove(modelButton,dock);
        modelMenu->model->setFocus(Qt::PopupFocusReason);
    }
    void populateModels(){
        const auto current=effectiveModel();
        const auto selected=effectiveEffort();
        const auto tier=selectedServiceTier();
        const auto tiers=pickerSpeeds();
        if(modelMenu->page==ModelPicker::Page::Settings){
            const auto name=current.isEmpty()?QString("选择模型"):displayModel(current);
            const auto metrics=modelMenu->model->fontMetrics();
            modelMenu->model->setText(metrics.elidedText(name,Qt::ElideRight,qMin(352,dock->width()-24)-70)+"   ›");
            modelMenu->model->setToolTip(name);
            modelMenu->model->setAccessibleName("选择模型 · "+name);
            modelMenu->effort->setText(selected.isEmpty()?QString("强度未确认"):effortLabel(selected));
            modelMenu->speed->setVisible(tiers.size()>1);
            modelMenu->speed->setText(tier.isEmpty()?QString("速度"):modelMenu->speed->fontMetrics().elidedText(tierLabel(tier),Qt::ElideRight,72));
            const auto action=tiers.size()==2 && tiers.contains(tier)
                ?"切换至 "+tierLabel(tiers.value(tier==tiers.first()?1:0)):QString("选择速度");
            modelMenu->speed->setToolTip(action);
            modelMenu->speed->setAccessibleName(action+" · "+tierLabel(tier));
            const auto efforts=pickerEfforts();
            QStringList labels;
            for(const auto &id:efforts)labels.append(effortLabel(id));
            modelMenu->slider->setLevels(labels,efforts.indexOf(selected));
            QString scope=modelSelectionScope();
            if(tier.isEmpty())scope+=" · 速度未确认";
            if(!threadId.isEmpty() && desktopSettingsThread==threadId)scope+=" · 桌面端接续";
            modelMenu->scope->setText(scope);
            modelMenu->scope->setToolTip("直发时，手动选择的模型和强度会用于这条对话的后续消息。速度只作用于本轮。\n桌面端接续时沿用桌面端设置。");
        }else{
            const bool browsingModels=modelMenu->page==ModelPicker::Page::Models;
            modelMenu->list->clear();
            auto addChoice=[this](const QString &id,const QString &name,bool checked){
                auto *item=new QListWidgetItem(name,modelMenu->list);
                item->setData(Qt::UserRole,id);
                item->setToolTip(name);
                if(checked)modelMenu->list->setCurrentItem(item);
            };
            if(browsingModels){
                for(const auto &value:models){
                    const auto option=value.toObject();
                    const auto id=option.value("id").toString();
                    addChoice(id,option.value("name").toString(id),id==current);
                }
            }else{
                for(const auto &id:tiers)addChoice(id,tierLabel(id),id==tier);
            }
            QString note;
            if(browsingModels){
                if(modelsLoading)note="正在读取模型…";
                else if(modelLoadFailed)note=modelsLoaded?"刷新失败，显示上次列表":"无法读取模型，请刷新重试";
                else if(models.isEmpty())note=ready?"暂无可选模型":"连接 Codex 后读取模型";
                else if(!modelId.isEmpty() && modelEntry(modelId).isEmpty())note=unavailableModel;
            }
            modelMenu->catalogStatus->setText(note);
            modelMenu->catalogStatus->setVisible(!note.isEmpty());
            modelMenu->refresh->setEnabled(ready && !modelsLoading);
            const int count=modelMenu->list->count();
            modelMenu->list->setVisible(count>0);
            modelMenu->list->setFixedHeight(count?2+qMin(count,6)*modelMenu->list->sizeHintForRow(0):0);
        }
        modelMenu->fitAbove(modelButton,dock);
    }
    void invalidateModelCatalog(){
        ++modelCatalogEpoch;
        models=QJsonArray();
        modelsLoaded=false;
        modelLoadFailed=false;
        modelsFetched.invalidate();
        modelRefreshAttempt.invalidate();
        refreshSpeedOptions();
    }
    void requestModels(bool force=false){
        if(!ready || !modelPreferencesChecked || modelsLoading || backend->stopping ||
           backend->process->state()!=QProcess::Running)return;
        constexpr qint64 maxAge=30*60*1000;
        if(!force && ((modelsFetched.isValid() && modelsFetched.elapsed()<maxAge) ||
                      (modelRefreshAttempt.isValid() && modelRefreshAttempt.elapsed()<30000)))return;
        const auto epoch=modelCatalogEpoch;
        const auto provider=modelProvider;
        modelsLoading=true;
        modelLoadFailed=false;
        modelRefreshAttempt.start();
        backend->call("models",{{"provider",provider}},[this,epoch,provider](const QJsonObject &result,const QString &error){
            modelsLoading=false;
            if(epoch==modelCatalogEpoch){
                modelLoadFailed=!error.isEmpty() || !result.value("models").isArray();
                if(!modelLoadFailed){
                    models=result.value("models").toArray();
                    modelsLoaded=true;
                    modelsFetched.start();
                    modelName=modelEntry(modelId).value("name").toString(modelName);
                }
            }
            refreshSpeedOptions();
            if(epoch!=modelCatalogEpoch && provider!=modelProvider && modelMenu->isVisible())requestModels();
            diagnostic();
        });
    }
    void refreshSpeedOptions(){
        updateModelButton();
        if(modelMenu->isVisible())populateModels();
    }
    void updateThreadSettings(const QJsonObject &settings,bool invalidateTier=false){
        const auto model=settings.value("model").toString(threadModel);
        const auto effort=settings.value("effort").toString(threadEffort);
        const bool same=threadModel==model && threadEffort==effort;
        const auto tier=settings.value("serviceTier").toString(same && !invalidateTier?threadTier:QString());
        if(same && tier==threadTier)return;
        threadModel=model;
        threadEffort=effort;
        threadTier=tier;
        refreshSpeedOptions();
    }
    QFont chatTextFont()const{
        QFont font=dock->font();
        font.setFamilies({"Microsoft YaHei UI","Segoe UI"});
        font.setPixelSize(chatFontSize);
        font.setHintingPreference(QFont::PreferFullHinting);
        font.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias));
        return font;
    }
    void setChatFontSize(int size){
        if(size==chatFontSize)return;
        chatFontSize=size;
        preferences->setValue("display/chatFontSize",size);
        const auto font=chatTextFont();
        composer->setFont(font);
        composer->document()->setDefaultFont(font);
        composer->fitText();
        for(auto *message:std::as_const(messageItems))message->setTextFont(font);
        scrollBottom();
    }
    void applyAppearance(){
        const bool dark=window->palette().color(QPalette::Window).lightness()<128;
        dock->setStyleSheet(sidebarStyleSheet(dark));
        if(pages->currentIndex()==1)renderShownEdit();
        composer->setCanvasColor(sidebarCanvasColor(dark));
        const QColor ink(dark?"#EAF0F8":"#1B1B1B");
        const QColor muted(dark?"#ABB7C8":"#5D697A");
        const QColor active(dark?"#152039":"#FFFFFF");
        messageInk=ink;
        for(auto *message:std::as_const(messageItems))message->setInk(ink);
        newButton->setIcon(sidebarGlyph(SidebarGlyph::Plus,ink));
        historyButton->setIcon(sidebarGlyph(SidebarGlyph::Chevron,ink,muted));
        desktopOpenButton->setIcon(sidebarGlyph(SidebarGlyph::OpenExternal,muted));
        jumpLatest->setIcon(sidebarGlyph(SidebarGlyph::Down,ink));
        detachButton->setIcon(sidebarGlyph(SidebarGlyph::Remove,muted));
        clearSelectionButton->setIcon(detachButton->icon());
        documentIcon=sidebarGlyph(SidebarGlyph::File,muted);
        selectionIcon=sidebarGlyph(SidebarGlyph::Selection,QColor(dark?"#9DBDFF":"#2857B4"));
        attachIcon=sidebarGlyph(SidebarGlyph::Plus,ink);
        sendIcon=sidebarGlyph(SidebarGlyph::Send,active,muted);
        stopIcon=sidebarGlyph(SidebarGlyph::Stop,active,muted);
        collapseIcon=sidebarGlyph(SidebarGlyph::FoldInput,muted);
        expandIcon=sidebarGlyph(SidebarGlyph::UnfoldInput,muted);
        modelButton->setIcon(sidebarGlyph(SidebarGlyph::Chevron,muted));
        const QColor accent(dark?"#8CB0FF":"#2456A6");
        contextRing->setColors(accent,QColor(dark?"#596675":"#BCC5D0"));
        modelMenu->speed->setIcon(sidebarGlyph(SidebarGlyph::Bolt,accent));
        modelMenu->reset->setIcon(sidebarGlyph(SidebarGlyph::Reset,muted));
        modelMenu->back->setIcon(sidebarGlyph(SidebarGlyph::Back,muted));
        modelMenu->slider->setColors(accent,muted,QColor(dark?"#3B4655":"#E3E7ED"),sidebarCanvasColor(dark));
        collapseButton->setIcon(composerCollapsed?expandIcon:collapseIcon);
        sendButton->setIcon(sendShowsStop?stopIcon:sendIcon);
        styleQuestionCard(dark);
        refreshTabs();
        showSourceState();
        composer->fitText();
    }
    void setupScrollNavigation(){
        chatViewport=scroll->viewport();
        jumpLatest=new QToolButton(scroll->parentWidget());
        jumpLatest->setObjectName("codexJumpLatest");
        jumpLatest->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        jumpLatest->setText("回到最新");
        jumpLatest->setFixedHeight(26);
        jumpLatest->setIconSize(QSize(15,15));
        jumpLatest->setToolTip("回到最新消息");
        jumpLatest->setAccessibleName("回到最新消息");
        jumpLatest->hide();
        chatViewport->installEventFilter(this);
        auto *bar=scroll->verticalScrollBar();
        connect(jumpLatest,&QToolButton::clicked,this,[this,bar]{
            stickToBottom=true;
            expandedHistory=false;
            trimHistoryWindow();updateOlderButton();
            bar->setValue(bar->maximum());
            scrollBottom();
        });
        connect(bar,&QScrollBar::valueChanged,this,[this,bar](int value){
            if(!scrolling && !preservingHistoryScroll)stickToBottom=bar->maximum()-value<60;
            updateJumpLatest();
        });
        connect(bar,&QScrollBar::rangeChanged,this,[this]{
            scrollBottom();
            updateJumpLatest();
        });
    }
    void updateJumpLatest(){
        if(!chatViewport || !jumpLatest)return;
        auto *bar=scroll->verticalScrollBar();
        const bool visible=!stickToBottom && bar->maximum()-bar->value()>=64 && chatViewport->height()>46;
        jumpLatest->setVisible(visible);
    }
    QAction *registerAction(QMenu *menu,const QString &name,QAction *value){
        QAction *registered=nullptr;
        QMetaObject::invokeMethod(window,"newManagedAction",Qt::DirectConnection,Q_RETURN_ARG(QAction*,registered),
            Q_ARG(QWidget*,menu),Q_ARG(QString,name),Q_ARG(QAction*,value));
        return registered?registered:value;
    }
    QString currentFile()const{QString value;QMetaObject::invokeMethod(window,"getCurrentFileName",Qt::DirectConnection,Q_RETURN_ARG(QString,value));return value;}
    static QString fileKey(const QString &file){
        if(!isTex(file) || !QFileInfo(file).isAbsolute())return {};
        auto path=QDir::cleanPath(QDir::fromNativeSeparators(file));
#ifdef Q_OS_WIN
        path=path.toCaseFolded();
#endif
        return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex());
    }
    QString threadKey()const{return threadId.isEmpty()?(draftSlot.isEmpty()?QString("new"):draftSlot):threadId;}
    QString draftKey()const{
        return documentKey.isEmpty()?threadKey():documentKey+"-"+threadKey();
    }
    QString bindingKey()const{return documentKey.isEmpty()?QString("conversation"):"documents/"+documentKey;}
    QString editKey()const{return documentKey+"/"+threadId;}
    bool hasDraft()const{return !draftImages.isEmpty() || !composer->toPlainText().trimmed().isEmpty();}
    void loadDraft(){
        auto key=draftKey();
        if(!documentKey.isEmpty() && !threadId.isEmpty() && !preferences->contains("draft/"+key)){
            const auto owner="legacyDraftOwner/"+threadId;
            if(preferences->value(owner,documentKey).toString()==documentKey &&
               (preferences->contains("draft/"+threadId) || preferences->contains("draftImages/"+threadId))){
                preferences->setValue(owner,documentKey);
                key=threadId;
            }
        }
        outgoing=QJsonDocument::fromJson(preferences->value("outgoing/"+draftKey()).toByteArray()).object();
        if(outgoing.value("state")=="preparing" ||
           (outgoing.value("state")=="slotWait" && !isWaitingSlot(draftKey())))outgoing.insert("state","rejected");
        else if(outgoing.value("state")=="sending" && !startingSlots.contains(draftKey()))outgoing.insert("state","uncertain");
        checkingDelivery=false;
        draftImages=preferences->value("draftImages/"+key).toStringList();
        restoreDraftText(preferences->value("draft/"+key).toString());
        rebuildImagePreviews();
    }
    void restoreDraftText(const QString &text){
        // Loading a tab or reclaiming a submission must not sync an intermediate
        // draft before the corresponding delivery/queue record has been updated.
        draftSaveTimer.stop();
        draftCheckpointTimer.stop();
        const QScopedValueRollback<bool> restoring(loadingDraft,true);
        composer->setPlainText(text);
        composerCharacters=composer->document()->characterCount();
    }
    void saveDraft(){
        draftSaveTimer.stop();
        draftCheckpointTimer.stop();
        writeDraft();
    }
    void writeDraft(){
        const auto key=draftKey();
        preferences->setValue("draft/"+key,composer->toPlainText());
        if(draftImages.isEmpty())preferences->remove("draftImages/"+key);
        else preferences->setValue("draftImages/"+key,draftImages);
    }
    void consumeDraft(const QString &text,const QJsonArray &images){
        for(const auto &image:images)unsubmittedImages.remove(image.toString());
        const auto removed=draftImages.removeIf([&images](const QString &path){return images.contains(path);});
        if(removed)rebuildImagePreviews();
        if(composer->toPlainText()==text)composer->clear();
    }
    void persistOutgoing(){
        const auto key="outgoing/"+draftKey();
        if(outgoing.isEmpty())preferences->remove(key);
        else preferences->setValue(key,QJsonDocument(outgoing).toJson(QJsonDocument::Compact));
        preferences->sync();
    }
    void bindSendThread(const QString &id){
        if(id.isEmpty() || id==threadId)return;
        const auto previousKey=draftKey();
        threadId=id;
        draftSlot.clear();
        if(tabSelections.contains(previousKey))tabSelections.insert(draftKey(),tabSelections.take(previousKey));
        saveTabSettings();
        saveConversation();
        if(!outgoing.isEmpty())outgoing.insert("threadId",id);
        saveDraft();
        preferences->remove("outgoing/"+previousKey);
        preferences->remove("draft/"+previousKey);
        preferences->remove("draftImages/"+previousKey);
        preferences->remove("tabOptions/"+previousKey);
        if(!followUps.isEmpty()){
            preferences->remove("queue/"+previousKey);
            saveFollowUps();
        }
        persistOutgoing();
    }
    void makePendingMessage(const QJsonObject &request){
        const auto images=request.value("images").toArray();
        pendingUser=addMessage("user",request.value("text").toString(),
            QString("pending-user-%1").arg(++messageCounter),{},false,int(images.size()));
        pendingUser->awaitingHistoryId=true;
        pendingUser->setDeliveryStatus("发送中");
        scrollBottom();
    }
    void takeOutgoing(const QJsonObject &request){
        outgoing={{"text",request.value("text")},{"images",request.value("images")},
                  {"threadId",threadId},{"previousTurn",latestHistoryTurn},{"state","preparing"},
                  {"clientMessageId",QUuid::createUuid().toString(QUuid::WithoutBraces)}};
        makePendingMessage(request);
        consumeDraft(request.value("text").toString(),request.value("images").toArray());
        saveDraft();
        persistOutgoing();
    }
    void removePendingMessage(){
        if(!pendingUser)return;
        messageLayout->removeWidget(pendingUser);
        messageItems.remove(pendingUser->itemId);
        pendingUser->hide();
        pendingUser->deleteLater();
        pendingUser=nullptr;
    }
    void acceptPendingMessage(const QString &turn){
        if(pendingUser){
            pendingUser->turnId=turn;
            pendingUser->setDeliveryStatus({});
            pendingUser=nullptr;
        }
        if(!outgoing.isEmpty()){
            outgoing={};
            persistOutgoing();
        }
    }
    void restoreOutgoing(){
        const auto images=outgoing.value("images").toArray();
        if(draftImages.size()+images.size()>maximumImages){
            setStatus("请先保存当前草稿或移除部分图片，再取回这条消息。",true);
            return;
        }
        const auto text=outgoing.value("text").toString();
        unconfirmedEdits.remove(outgoing.value("clientMessageId").toString());
        const auto current=composer->toPlainText();
        for(const auto &image:images)draftImages.append(image.toString());
        rebuildImagePreviews();
        if(!text.isEmpty())restoreDraftText(current.isEmpty()?text:current+"\n\n"+text);
        saveDraft();
        outgoing={};
        persistOutgoing();
        setStatus("已将原消息取回输入框。");
        updateControls();
    }
    void failOutgoing(bool rejected){
        removePendingMessage();
        if(outgoing.isEmpty())return;
        outgoing.insert("state",rejected?"rejected":"uncertain");
        persistOutgoing();
        if(rejected && !hasDraft())restoreOutgoing();
    }
    void openInDesktop(){
        const QUuid id(threadId);
        if(id.isNull())return;
        const QUrl url("codex://threads/"+id.toString(QUuid::WithoutBraces));
        if(!QDesktopServices::openUrl(url))setStatus("无法打开 Codex 桌面端。对话 ID："+threadId,true);
    }
    QString desktopFeedbackText()const{
        const bool desktopActive=generatingReply() && (desktopQueueTurn || otherTurnRunning);
        const bool refused=feedbackStatusReason=="desktopOwner" && feedbackStatusTurn==controlledTurn();
        if((!desktopActive && !refused) || QUuid(threadId).isNull())return {};
        if(outgoing.value("expectedTurn")==feedbackStatusTurn && outgoing.value("state")=="rejected")
            return outgoing.value("text").toString();
        return composer->toPlainText();
    }
    void scheduleDeliveryCheck(){
        const auto state=outgoing.value("state").toString();
        if(pendingUser || busy || !ready || checkingDelivery || deliveryTimer.isActive() ||
           outgoing.value("threadId").toString().isEmpty() || outgoing.value("clientMessageId").toString().isEmpty() ||
           (state!="uncertain" && state!="queued" && state!="possible" && state!="tracking"))return;
        const int maxChecks=state=="tracking" || state=="queued"?90:8;
        if(deliveryChecks<maxChecks){
            deliveryTimer.start(qMin(15000,1000<<qMin(4,deliveryChecks)));
            ++deliveryChecks;
        }else setStatus("暂未收到完整回执。消息已保留，可手动核对原对话。");
    }
    void checkOutgoingHistory(){
        if(outgoing.isEmpty() || checkingDelivery || !ready || pendingUser ||
           isWaitingSlot(draftKey()) || startingSlots.contains(draftKey()))return;
        deliveryTimer.stop();
        const auto id=outgoing.value("threadId").toString();
        if(id.isEmpty()){
            outgoing.insert("state","possible");
            persistOutgoing();
            setStatus("未收到对话 ID。请先在 Codex 的「最近」中核对首条消息。",true);
            updateControls();
            return;
        }
        const auto view=conversationView;
        const auto clientId=outgoing.value("clientMessageId").toString();
        const auto expected=outgoing.value("expectedTurn").toString();
        QJsonObject query{{"threadId",id}};
        if(!clientId.isEmpty())query.insert("deliveryClientId",clientId);
        const auto previous=outgoing.value("previousTurn").toString();
        if(!previous.isEmpty())query.insert("afterTurn",previous);
        checkingDelivery=true;
        updateControls();
        backend->call("read",query,[this,view,id,clientId,previous,expected](const QJsonObject &result,const QString &error){
            if(view!=conversationView || outgoing.value("threadId").toString()!=id ||
               outgoing.value("clientMessageId").toString()!=clientId)return;
            checkingDelivery=false;
            if(!error.isEmpty()){
                setStatus("暂时无法核对原对话。"+error,true);
                scheduleDeliveryCheck();
                updateControls();
                return;
            }
            const auto observed=outgoing.value("turnId").toString();
            const auto text=outgoing.value("text").toString();
            const auto images=outgoing.value("images").toArray().size();
            bool possible=false;
            const auto delivered=result.value("deliveryTurnId").toString();
            bool confirmed=!delivered.isEmpty() && (expected.isEmpty() || delivered==expected);
            for(const auto &entry:result.value("messages").toArray()){
                const auto message=entry.toObject();
                const auto turn=message.value("turnId").toString();
                if(message.value("role")!="user" || (!expected.isEmpty() && turn!=expected))continue;
                const auto seenClientId=message.value("clientMessageId").toString();
                if(!clientId.isEmpty() && !seenClientId.isEmpty()){
                    if(seenClientId==clientId)confirmed=true;
                    continue;
                }
                if(turn==previous || message.value("text").toString()!=text ||
                   message.value("imageCount").toInt()!=images)continue;
                if(!observed.isEmpty() && observed==turn)confirmed=true;
                possible=true;
            }
            if(confirmed){
                const auto state=result.value("deliveryTurnStatus").toString();
                const bool track=expected.isEmpty() && !delivered.isEmpty() && !state.isEmpty() &&
                    !result.value("deliveryTerminal").toBool() && unconfirmedEdits.contains(clientId);
                if(track){
                    outgoing.insert("state","tracking");
                    outgoing.insert("turnId",delivered);
                    setStatus("已确认送达，正在同步回复。");
                }else{
                    const auto edit=unconfirmedEdits.take(clientId);
                    outgoing={};
                    setStatus("已在原对话确认这条消息。");
                    if(!edit.token.isEmpty() && edit.thread==id && edit.document==documentKey &&
                       result.value("threadId")==id && result.value("deliveryTerminal").toBool() &&
                       state=="completed" && !delivered.isEmpty() && (edit.turn.isEmpty() || edit.turn==delivered)){
                        auto recovered=edit;
                        recovered.turn=delivered;
                        const auto messages=result.value("deliveryMessages").toArray();
                        if(recovered.origin.recover(id,delivered,clientId,messages))
                            deferredEdits.insert(editKey(),recovered);
                        for(const auto &value:messages)
                            mergeHistoryMessage(value.toObject(),false);
                        offerDeferredEdit();
                    }
                }
            }else if(expected.isEmpty() && result.value("deliveryQueued").toBool()){
                outgoing.insert("state","queued");
                setStatus("这条消息已交给 Codex，正等待开始。");
            }else if(result.value("latestTurnStatus")=="inProgress" && !possible){
                setStatus("原对话仍在运行，稍后可再次核对。");
            }else if(!clientId.isEmpty()){
                outgoing.insert("state","possible");
                setStatus(possible?"原对话中有相同内容，请打开核对。":
                    "暂未确认这条消息。请核对原对话和待发送记录后，再取回或重试。",true);
            }else{
                outgoing.insert("state",possible?"possible":"checked");
                setStatus(possible?"原对话中有相同内容，请打开核对。":"历史中未找到该消息。可取回编辑后再发送。",possible);
            }
            persistOutgoing();
            if(id==threadId && !busy && !loadingHistory && !outgoing.contains("expectedTurn"))refreshHistory();
            scheduleDeliveryCheck();
            updateControls();
        });
    }
    void showDeliveryActions(){
        if(isWaitingSlot(draftKey())){cancelWaitingTask();return;}
        QMenu menu(deliveryButton);
        const auto state=outgoing.value("state").toString();
        if(state!="rejected"){
            menu.addAction("核对原对话",this,&SidebarController::checkOutgoingHistory)->setEnabled(ready);
            if(!threadId.isEmpty())menu.addAction("在 Codex 桌面端打开",this,&SidebarController::openInDesktop);
        }
        if(state=="rejected" || state=="checked")
            menu.addAction("取回原消息",this,&SidebarController::restoreOutgoing);
        if(state=="possible"){
            menu.addAction("确认未送达，取回原消息",this,&SidebarController::restoreOutgoing);
            menu.addAction("确认已送达，清除发送记录",this,[this]{
                unconfirmedEdits.remove(outgoing.value("clientMessageId").toString());
                outgoing={};
                persistOutgoing();
                updateControls();
            });
        }
        menu.exec(deliveryButton->mapToGlobal(QPoint(0,-menu.sizeHint().height())));
    }
    void rebuildImagePreviews(){
        while(auto *item=imageGrid->takeAt(0)){
            if(auto *widget=item->widget()){widget->hide();widget->deleteLater();}
            delete item;
        }
        for(qsizetype index=0;index<draftImages.size();++index){
            const auto path=draftImages.at(index);
            auto *tile=new QFrame(imageRow);
            tile->setObjectName("codexImageTile");
            tile->setFixedSize(46,36);
            auto *thumbnail=new QToolButton(tile);
            thumbnail->setObjectName("codexImagePreview");
            thumbnail->setGeometry(2,2,42,32);
            thumbnail->setAccessibleName(QString("预览图片 %1").arg(index+1));
            thumbnail->setToolTip(thumbnail->accessibleName());
            thumbnail->setIconSize(QSize(42,32));
            QImageReader reader(path);
            if(reader.size().isValid())reader.setScaledSize(reader.size().scaled(42,32,Qt::KeepAspectRatio));
            const auto image=reader.read();
            if(image.isNull())thumbnail->setText("图片");
            else thumbnail->setIcon(QIcon(QPixmap::fromImage(image)));
            connect(thumbnail,&QToolButton::clicked,this,[this,path]{previewImage(path);});
            auto *remove=new QToolButton(tile);
            remove->setObjectName("codexImageRemove");
            remove->setGeometry(30,0,16,16);
            remove->setText("×");
            const auto label=QString("移除图片 %1").arg(index+1);
            remove->setToolTip(label);
            remove->setAccessibleName(label);
            connect(remove,&QToolButton::clicked,this,[this,path]{
                if(!draftImages.removeOne(path))return;
                rebuildImagePreviews();composer->setFocus();saveDraft();preferences->sync();updateControls();
                // Only reclaim a thumbnail created and explicitly discarded before its first send.
                if(preferences->status()==QSettings::NoError && unsubmittedImages.remove(path))QFile::remove(path);
            });
            imageGrid->addWidget(tile,index/5,index%5);
        }
        imageRow->setVisible(!draftImages.isEmpty());
        updateComposerHeightLimit();
    }
    void previewImage(const QString &path){
        QImageReader reader(path);
        const auto room=window->screen()->availableGeometry().size()*0.72;
        if(reader.size().isValid() && (reader.size().width()>room.width() || reader.size().height()>room.height()))
            reader.setScaledSize(reader.size().scaled(room,Qt::KeepAspectRatio));
        const auto image=reader.read();
        if(image.isNull()){setStatus("无法打开这张图片。",true);return;}
        auto *dialog=new QDialog(window);
        dialog->setObjectName("codexImagePreviewDialog");
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle("图片预览");
        auto *layout=new QVBoxLayout(dialog);
        auto *label=new QLabel(dialog);
        label->setPixmap(QPixmap::fromImage(image));
        label->setAccessibleName("已附带图片");
        layout->addWidget(label);
        auto *close=new QPushButton("关闭",dialog);
        connect(close,&QPushButton::clicked,dialog,&QDialog::close);
        layout->addWidget(close,0,Qt::AlignRight);
        dialog->show();
    }
    bool storeImage(QImage image){
        if(image.isNull())return false;
        if(image.width()>maximumImageSide || image.height()>maximumImageSide)
            image=image.scaled(maximumImageSide,maximumImageSide,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        const auto directory=QFileInfo(preferences->fileName()).absoluteDir().absoluteFilePath("images");
        if(!QDir().mkpath(directory))return false;
        const auto path=QDir(directory).absoluteFilePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".png");
        QSaveFile output(path);
        if(!output.open(QIODevice::WriteOnly) || !image.save(&output,"PNG") || output.pos()>maximumImageBytes || !output.commit())return false;
        draftImages.append(path);
        unsubmittedImages.insert(path);
        return true;
    }
    void pasteImages(const QMimeData *source){
        const auto initial=draftImages.size();
        if(initial>=maximumImages){setStatus("每条消息最多可附 10 张图片。",true);return;}
        const auto data=source->imageData();
        auto image=qvariant_cast<QImage>(data);
        if(image.isNull() && data.canConvert<QPixmap>())image=qvariant_cast<QPixmap>(data).toImage();
        if(image.isNull()){
            for(const auto &mime:{"image/png","image/jpeg"}){
                if(!source->hasFormat(mime))continue;
                const auto bytes=source->data(mime);
                if(bytes.size()<=maximumImageBytes)image=QImage::fromData(bytes);
                if(!image.isNull())break;
            }
        }
        bool failed=false,full=false;
        if(!image.isNull())failed=!storeImage(std::move(image));
        else for(const auto &url:source->urls()){
            if(!localImageUrl(url))continue;
            if(draftImages.size()>=maximumImages){full=true;break;}
            const auto path=url.toLocalFile();
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const auto size=reader.size();
            if(size.width()>maximumImageSide || size.height()>maximumImageSide)
                reader.setScaledSize(size.scaled(maximumImageSide,maximumImageSide,Qt::KeepAspectRatio));
            if(QFileInfo(path).size()>maximumImageBytes || !storeImage(reader.read()))failed=true;
        }
        if(draftImages.size()!=initial){rebuildImagePreviews();saveDraft();preferences->sync();}
        if(full)setStatus("每条消息最多可附 10 张图片。",true);
        else if(failed || draftImages.size()==initial)setStatus("图片无法读取或超过 20 MB，请换一张图片重试。",true);
        else setStatus({});
        updateControls();
    }
    void saveConversation(){
        const auto key=bindingKey();
        preferences->setValue(key+"/id",threadId);
        preferences->setValue(key+"/title",title);
        preferences->setValue(key+"/projectId",newProjectId);
        preferences->setValue(key+"/projectName",newProjectName);
        preferences->setValue(key+"/projectCwd",newProjectCwd);
        preferences->setValue(key+"/draftSlot",draftSlot);
        persistTabs(key);
    }
    void migrateFollowUps(){
        // Earlier versions kept every manuscript in a single thread queue.
        const auto legacy="queue/"+threadKey();
        if(!preferences->contains(legacy))return;
        const auto entries=QJsonDocument::fromJson(preferences->value(legacy).toByteArray()).array();
        QHash<QString,QJsonArray> byDocument;
        QJsonArray unbound;
        for(const auto &entry:entries){
            const auto snapshot=entry.toObject().value("snapshot").toObject();
            const auto source=fileKey(snapshot.value("file").toString());
            if(source.isEmpty()){
                unbound.append(entry);
                continue;
            }
            byDocument["queue/"+source+"-"+threadKey()].append(entry);
        }
        if(byDocument.isEmpty())return;
        for(auto it=byDocument.cbegin();it!=byDocument.cend();++it){
            auto merged=it.value();
            const auto current=QJsonDocument::fromJson(preferences->value(it.key()).toByteArray()).array();
            for(const auto &entry:current)merged.append(entry);
            preferences->setValue(it.key(),QJsonDocument(merged).toJson(QJsonDocument::Compact));
        }
        // An old unattached draft has no reliable source document. Keep it with the unbound chat.
        if(unbound.isEmpty())preferences->remove(legacy);
        else preferences->setValue(legacy,QJsonDocument(unbound).toJson(QJsonDocument::Compact));
        preferences->sync();
    }
    void loadFollowUps(){
        queueMenu->hide();
        migrateFollowUps();
        followUps=QJsonDocument::fromJson(preferences->value("queue/"+draftKey()).toByteArray()).array();
        queuePaused=!followUps.isEmpty();
    }
    void saveFollowUps(){
        const auto key="queue/"+draftKey();
        if(followUps.isEmpty()){
            preferences->remove(key);
            queuePaused=false;
        }else preferences->setValue(key,QJsonDocument(followUps).toJson(QJsonDocument::Compact));
        preferences->sync();
    }
    bool followUpMode()const{
        return busy || otherTurnRunning || (!followUps.isEmpty() && !queuePaused);
    }
    bool canQueueDraft()const{
        if(backgroundTurns.contains(threadId))return false;
        return followUpMode() && ready && !composerCollapsed && !threadId.isEmpty() &&
            !pendingUser && !loadingHistory && !followUpPending && (!busy || replyPhase==ReplyPhase::Generating);
    }
    bool canSteer()const{
        return ready && !composerCollapsed && generatingReply() && !controlledTurn().isEmpty() &&
            !waitingForFeedbackSync() && !pendingUser && !loadingHistory && !cancelRequested && !followUpPending;
    }
    bool generatingReply()const{
        return busy?replyPhase==ReplyPhase::Generating:otherTurnRunning;
    }
    QString controlledTurn()const{
        return busy?activeTurnId:(otherTurnRunning?latestHistoryTurn:QString());
    }
    bool waitingForFeedbackSync()const{
        return feedbackStatusReason=="turnEnded" && feedbackStatusTurn==controlledTurn();
    }
    void openFollowUps(){
        queueMenu->clear();
        const bool canManage=!pendingUser && !followUpPending;
        const auto view=conversationView;
        if(queuePaused){
            auto *resume=queueMenu->addAction("继续发送排队消息");
            resume->setObjectName("codexQueueResume");
            resume->setEnabled(ready && canManage);
            connect(resume,&QAction::triggered,this,[this,view]{
                if(view!=conversationView || pendingUser || followUpPending)return;
                queuePaused=false;updateControls();scheduleQueuedSend();
            });
            queueMenu->addSeparator();
        }
        for(qsizetype index=0;index<followUps.size();++index){
            const auto entry=followUps.at(index);
            const auto request=entry.toObject().value("request").toObject();
            const auto text=request.value("text").toString();
            const auto images=request.value("images").toArray();
            const auto preview=text.trimmed().isEmpty()?QString("图片 %1 张").arg(images.size()):text.simplified();
            auto *item=queueMenu->addMenu(QString("%1. %2").arg(index+1)
                .arg(queueMenu->fontMetrics().elidedText(preview,Qt::ElideRight,220).replace('&',"&&")));
            item->setEnabled(canManage);
            auto *edit=item->addAction("取回编辑");
            edit->setObjectName("codexQueueEdit");
            edit->setEnabled(!hasDraft());
            edit->setToolTip("取回草稿后，可确认要附带的当前文稿或选区");
            connect(edit,&QAction::triggered,this,[this,view,index,entry,text,images]{
                if(view!=conversationView || pendingUser || followUpPending || hasDraft() || followUps.at(index)!=entry)return;
                followUps.removeAt(index);
                if(composerCollapsed)collapseButton->click();
                for(const auto &image:images)draftImages.append(image.toString());
                rebuildImagePreviews();
                restoreDraftText(text);composer->setFocus();saveDraft();saveFollowUps();updateControls();
            });
            if(index>0){
                auto *first=item->addAction("移到队首");
                first->setObjectName("codexQueueFirst");
                connect(first,&QAction::triggered,this,[this,view,index,entry]{
                    if(view!=conversationView || pendingUser || followUpPending || followUps.at(index)!=entry)return;
                    const auto queued=followUps.at(index);followUps.removeAt(index);followUps.prepend(queued);
                    saveFollowUps();updateControls();
                });
            }
        }
        queueMenu->popup(queueButton->mapToGlobal(QPoint(0,-queueMenu->sizeHint().height())));
    }
    void scheduleQueuedSend(){
        if(followUps.isEmpty() || queuePaused)return;
        const auto view=conversationView;
        QTimer::singleShot(0,this,[this,view]{
            if(view!=conversationView || followUps.isEmpty() || queuePaused || quitting || !dock->isVisible() || !ready ||
               busy || pendingUser || loadingHistory || refreshingHistory || followUpPending || otherTurnRunning ||
               threadReserved(threadId) ||
               !outgoing.isEmpty() || fileKey(currentFile())!=documentKey)return;
            const auto next=followUps.first().toObject();
            const auto request=next.value("request").toObject();
            const auto snapshot=next.value("snapshot").toObject();
            const auto source=snapshot.value("file").toString();
            const bool sameDocument=documentKey.isEmpty()
                ? source==currentFile() && (!source.isEmpty() || snapshot.value("title").toString()==window->windowTitle())
                : fileKey(source)==documentKey;
            const auto error=(!snapshot.isEmpty() && (!sameDocument || !attachContext))
                ? QString("排队消息的文稿附件已变化，请取回编辑并核对附件。")
                : modelSelectionError(request);
            if(!error.isEmpty()){
                queuePaused=true;
                saveFollowUps();
                setStatus(error+" 待发送消息已保留。",true);
                updateControls();
                return;
            }
            setStatus({});
            if(snapshot.value("scope")=="selection" || snapshot.value("selectionFallback").toBool()){
                refreshQueuedSelection(next,snapshot,request);
                return;
            }
            beginTurn(snapshot,request,true);
        });
    }
    void updateOtherTurn(const QString &latest,const QString &status){
        const auto previous=std::exchange(latestHistoryTurn,latest);
        if(otherTurnRunning && previous!=latest)cancelRequested=false;
        if(otherTurnRunning && status!="inProgress" && status!="completed" && !followUps.isEmpty())queuePaused=true;
        if(otherTurnRunning && status!="inProgress" && !busy){
            if(cancelRequested && status=="interrupted")replyPhase=ReplyPhase::Stopped;
            cancelRequested=false;
        }
        otherTurnRunning=status=="inProgress" && !backgroundTurns.contains(threadId);
        if(!busy && !feedbackStatusTurn.isEmpty() && feedbackStatusTurn==previous && (!otherTurnRunning || previous!=latest))
            setStatus(otherTurnRunning?QString():feedbackReadyStatus());
    }
    QString feedbackReadyStatus()const{
        if(!outgoing.isEmpty())return "上一轮已结束，可以取回未发送的反馈。";
        return hasDraft()?QString("上一轮已结束，可以发送保留的反馈。"):QString();
    }
    void setStatus(const QString &message,bool error=false){
        feedbackStatusTurn.clear();
        feedbackStatusReason.clear();
        status->setText(message);
        status->setVisible(!message.isEmpty());
        lastError=error?message:QString();
        styleState(status,"problem",error);
        updateRunStatus();
        updateComposerHeightLimit();
        diagnostic();
    }
    void updateRunStatus(){
        QString label,description;
        if(busy){
            if(replyPhase==ReplyPhase::Applying){label="应用中";description="正在校验并修改当前文稿。";}
            else if(cancelRequested){label="停止中";description="正在等待 Codex 确认停止。";}
            else if(replyPhase==ReplyPhase::Preparing){label="准备中";description="正在读取当前文稿或选区。";}
            else if(replyPhase==ReplyPhase::Generating){
                label="生成中";
                description="Codex 已接收消息，正在生成回复。";
            }
            else if(desktopQueueTurn){label="等待开始";description="消息已交给 Codex 桌面端。";}
            else {label="发送中";description="正在等待 Codex 接收问题。";}
        }else if(connecting){label="连接中";description="正在连接本机 Codex。";}
        else if(ready && otherTurnRunning){label="生成中";description="同一条对话正在另一端生成回复。";}
        else if(isWaitingSlot(draftKey())){label="等待中";description="空出任务名额后将自动发送。";}
        else if(startingSlots.contains(draftKey())){label="发送中";description="正在等待 Codex 确认。";}
        else if(backgroundTurns.contains(threadId)){label="另一文稿";description="此对话正在处理另一份文稿，切回原文稿可继续操作。";}
        else if(!lastError.isEmpty()){label=ready?"有异常":"连接异常";description=lastError;}
        else if(!ready){label="未连接";description="展开侧栏时会连接 Codex。";}
        else if(loadingHistory){label="加载中";description="正在读取对话记录。";}
        else if(replyPhase==ReplyPhase::Stopped){label="已停止";description="这一轮已停止，已发送的内容可在对话中查看。";}
        else {label="就绪";description="Codex 已连接，可以发送。";}
        const auto previousLabel=runStatus->text();
        const bool visible=label!="就绪" && !generatingReply() && !cancelRequested && status->isHidden();
        runStatus->setText(label);
        runStatus->setToolTip(description);
        runStatus->setAccessibleName("运行状态："+label);
        const bool changed=runStatus->isHidden()==visible || previousLabel!=label;
        runStatus->setVisible(visible);
        if(changed)updateModelButton();
        const bool active=busy || connecting || (ready && otherTurnRunning);
        styleState(runStatus,"active",active);
        styleState(runStatus,"problem",!active && !lastError.isEmpty());
    }
    void updateControls(){
        const bool active=busy || otherTurnRunning;
        const bool currentDocument=!backgroundTurns.contains(threadId) && !waitingOnThread(threadId) &&
                                   !startingSlots.contains(draftKey()) && !writingThreads.contains(threadId) &&
                                   fileKey(currentFile())==documentKey;
        const bool canSend=!composerCollapsed && ready && !active && !pendingUser && !loadingHistory && !followUpPending;
        const bool canSubmit=currentDocument && outgoing.isEmpty() && (active?canSteer():canSend);
        const auto delivery=outgoing.value("state").toString();
        const bool needsRecovery=!outgoing.isEmpty() && !pendingUser && !startingSlots.contains(draftKey());
        deliveryButton->setVisible(needsRecovery);
        deliveryButton->setEnabled(!checkingDelivery);
        const int waiting=waitingIndex(draftKey());
        syncWaitingBubble(waiting);
        deliveryButton->setToolTip(waiting>=0?outgoing.value("text").toString().left(400):QString());
        deliveryButton->setText(waiting>=0?QString("等待第 %1 位 · 取消并取回").arg(waiting+1):delivery=="rejected"?"取回未发送消息":
                               checkingDelivery?"正在核对原对话…":"处理未确认消息");
        desktopOpenButton->setVisible(!QUuid(threadId).isNull());
        const bool sendDraft=canSubmit && hasDraft();
        const bool hasQueue=!followUps.isEmpty();
        queueButton->setVisible(hasQueue);
        if(hasQueue)queueButton->setText(QString(queuePaused?"排队已暂停 · %1 条 ▾":"待发送 %1 条 ▾").arg(followUps.size()));
        const bool applying=replyPhase==ReplyPhase::Applying;
        const bool sendCorrection=generatingReply() && sendDraft;
        const bool syncingFeedback=waitingForFeedbackSync();
        const bool showStop=active && !applying && !sendCorrection && !syncingFeedback;
        sendButton->setVisible(!composerCollapsed || active);
        sendButton->setEnabled(showStop?(!cancelRequested && (busy || !controlledTurn().isEmpty())):sendDraft);
        if(sendShowsStop!=showStop){
            sendShowsStop=showStop;
            sendButton->setIcon(showStop?stopIcon:sendIcon);
        }
        const QString sendLabel=syncingFeedback?"正在同步上一轮":applying?"正在应用修改":(showStop?(cancelRequested?"正在停止":"停止回复"):
                                                     (sendCorrection?"纠正当前回复":"发送"));
        QString sendTip=sendLabel;
        if(!desktopFeedbackText().trimmed().isEmpty())sendTip="尝试纠正当前回复（Enter）\n右键复制文字并打开桌面端";
        else if(showStop && desktopQueueTurn)sendTip="尝试停止桌面端回复\n如未能停止，可从顶部打开原对话。";
        else if(sendCorrection)sendTip="纠正当前回复（Enter）\n右键可停止回复";
        sendButton->setToolTip(sendTip);
        sendButton->setAccessibleName(sendLabel);
        const bool canSwitch=documentViewCanSwitch();
        composer->canSubmit=canSubmit;
        composer->canAlternate=currentDocument && outgoing.isEmpty() && hasDraft() && canQueueDraft();
        modelButton->setEnabled(canSwitch);
        if(busy || pendingUser)modelMenu->hide();
        threadPicker->setEnabled(canSwitch);
        historyButton->setEnabled(canSwitch);
        newButton->setEnabled(canSwitch);
        syncQuestionCard();
        refreshTabs();
        updateComposerHeightLimit();
        updateRunStatus();
        pumpTaskSlots();
        diagnostic();
    }
    QWidget *currentTeXEditor() const {
        const int index=window->metaObject()->indexOfMethod("currentEditor()");
        if(index>=0){
            const auto method=window->metaObject()->method(index);
            QVariant value(method.returnMetaType());
            if(value.isValid() && method.invoke(window,Qt::DirectConnection,QGenericReturnArgument(method.typeName(),value.data())) &&
               value.canConvert<QObject*>())
                return qobject_cast<QWidget*>(value.value<QObject*>());
        }
        for(auto *widget=window->focusWidget();widget;widget=widget->parentWidget())
            if(widget->inherits("QEditor"))return widget;
        return nullptr;
    }
    void refreshEditorWatch(bool force=false){
        if(!dock->isVisible() || quitting || editorBuild->changingContext())return;
        auto *editor=currentTeXEditor();
        const auto file=currentFile();
        const bool changed=editor!=sourceEditor || file!=observedFile;
        if(editor!=sourceEditor){
            for(const auto &signal:std::as_const(editorSignals))QObject::disconnect(signal);
            editorSignals.clear();
            if(sourceEditor)sourceEditor->removeEventFilter(this);
            if(sourceViewport)sourceViewport->removeEventFilter(this);
            watchingCursor=false;
            sourceEditor=editor;
            auto *area=qobject_cast<QAbstractScrollArea*>(editor);
            sourceViewport=area?area->viewport():nullptr;
            if(editor){
                editor->installEventFilter(this);
                if(sourceViewport)sourceViewport->installEventFilter(this);
                editorSignals.append(connect(editor,&QObject::destroyed,this,[this]{
                    QTimer::singleShot(0,this,[this]{refreshEditorWatch(true);});
                }));
                const auto *meta=editor->metaObject();
                const auto refresh=metaObject()->method(metaObject()->indexOfSlot("queueSourceRefresh()"));
                const auto edited=metaObject()->method(metaObject()->indexOfSlot("sourceTextEdited()"));
                for(int i=0;i<meta->methodCount();++i){
                    const auto signal=meta->method(i);
                    if(signal.methodType()!=QMetaMethod::Signal)continue;
                    if(signal.name()=="cursorPositionChanged" || signal.name()=="selectionChanged"){
                        const auto connection=QObject::connect(editor,signal,this,refresh);
                        editorSignals.append(connection);
                        watchingCursor=watchingCursor || bool(connection);
                    }else if(signal.name()=="textChanged"){
                        editorSignals.append(QObject::connect(editor,signal,this,edited));
                    }
                }
            }
        }
        if(changed){
            observedFile=file;
            pinnedSelection={};
            selectionFallback=false;
            sourceState={};
            selectionDismissed=false;
            closeSelectionPreview();
            showSourceState();
            if(threadId.isEmpty())refreshFollowUpPreference();
        }
        syncDocumentConversation(file);
        if(force && !deferredOrder.isEmpty() && fileKey(file)==documentKey)scheduleDocumentEdits();
        if(changed || (force && (editor || !file.isEmpty() || sourceState.contains("scope"))))queueSourceRefresh();
    }
    void watchMacroActions(){
        // TeXstudio can replace these managed actions when the macro list is edited.
        for(auto *action:window->findChildren<QAction*>()){
            if(action->objectName().startsWith("main/macros/") && !action->menu())
                connect(action,&QAction::triggered,this,&SidebarController::sourceMacroTriggered,Qt::UniqueConnection);
        }
    }
    void sourceMacroTriggered(){
        // A user macro can modify the shared cursor without emitting an editor signal.
        if(!runningHostMacro && sender()!=hostAction.data())queueSourceRefresh();
    }
    Q_SLOT void queueSourceRefresh(){
        if(attachContext && dock->isVisible() && !quitting)selectionTimer.start(40);
    }
    Q_SLOT void sourceTextEdited(){
        if(sender()!=sourceEditor.data() || !attachContext || !dock->isVisible())return;
        if(!previewFrame->isHidden()){
            closeSelectionPreview();
            showSourceState();
        }
        queueSourceRefresh();
    }
    void readSourceState(){
        if(!attachContext || !dock->isVisible() || quitting)return;
        if(hostCallback){selectionTimer.start(80);return;}
        requestHost("sourceState",{},[this](const QJsonObject &value){
            if(attachContext && dock->isVisible() && value.value("ok").toBool())
                setSourceState(value.value("context").toObject());
        });
    }
    bool sameSource(const QJsonObject &a,const QJsonObject &b) const {
        return a.value("scope")==b.value("scope") && a.value("file")==b.value("file") &&
               (!a.value("file").toString().isEmpty() || a.value("title")==b.value("title")) &&
               (a.value("scope").toString()!="selection" || a.value("range")==b.value("range"));
    }
    void setSourceState(const QJsonObject &state,bool keepSelectionDismissal=false){
        if(sameSource(state,sourceState))return;
        if(!keepSelectionDismissal){pinnedSelection={};selectionFallback=false;}
        if(!keepSelectionDismissal || state.value("scope")!="selection")selectionDismissed=false;
        closeSelectionPreview();
        sourceState={};
        if(state.contains("scope")){
            for(const QString &key:{"scope","file","title","range"})
                if(state.contains(key))sourceState.insert(key,state.value(key));
        }
        showSourceState();
        diagnostic();
    }
    QJsonObject attachedSourceState()const{
        if(!pinnedSelection.isEmpty())return pinnedSelection;
        if(!selectionDismissed)return sourceState;
        auto state=sourceState;
        state.insert("scope","document");
        state.remove("range");
        return state;
    }
    QString selectedLineLabel() const {
        const auto range=attachedSourceState().value("range").toArray();
        if(range.size()!=4)return "已选中文本";
        const int first=range.at(0).toInt()+1;
        const int last=qMax(first,range.at(2).toInt()+(range.at(3).toInt()==0?0:1));
        return first==last?QString("已选中第 %1 行").arg(first):QString("已选中第 %1–%2 行").arg(first).arg(last);
    }
    void showSourceState(){
        const QString file=sourceState.value("file").toString(observedFile);
        const QString filename=file.isEmpty()?"当前文稿":QFileInfo(file).fileName();
        const bool hasDocument=sourceEditor || !file.isEmpty() || sourceState.contains("scope");
        const bool selected=attachContext && attachedSourceState().value("scope").toString()=="selection";
        const bool open=!previewFrame->isHidden() && !previewingDocument;
        const bool horizontal=selected && dock->width()>=440;
        const auto direction=horizontal?QBoxLayout::LeftToRight:QBoxLayout::TopToBottom;
        if(attachmentLayout->direction()!=direction)attachmentLayout->setDirection(direction);
        if(horizontal){
            const int width=selectionButton->fontMetrics().horizontalAdvance(selectedLineLabel()+"   ▾")+72;
            selectionRow->setFixedWidth(qMin(width,qMin(790,dock->width())/2-20));
        }else{
            selectionRow->setMinimumWidth(0);
            selectionRow->setMaximumWidth(QWIDGETSIZE_MAX);
        }
        const auto updateLabel=[this,horizontal](QPushButton *button,const QString &label,const QString &help,const QIcon &icon){
            int rowWidth=qMin(790,dock->width())-40;
            if(horizontal)rowWidth=button==selectionButton?selectionRow->width():rowWidth-selectionRow->width()-4;
            const auto width=qMax(56,rowWidth-68);
            const auto visible=button->fontMetrics().elidedText(label,Qt::ElideMiddle,width);
            if(button->text()!=visible)button->setText(visible);
            if(button->icon().cacheKey()!=icon.cacheKey())button->setIcon(icon);
            button->setAccessibleName(label);
            button->setToolTip(help);
        };
        if(!attachContext)
            updateLabel(attachButton,"附带当前文稿","附带当前文稿及其中的选区",attachIcon);
        else if(hasDocument)
            updateLabel(attachButton,"全文  "+filename+(!previewFrame->isHidden() && previewingDocument?"  ▴":""),
                "预览当前文稿\n"+file,documentIcon);
        else
            updateLabel(attachButton,"尚未打开文稿","打开文稿后可附带全文和选区",documentIcon);
        attachButton->setEnabled(!attachContext || hasDocument);
        detachButton->setVisible(attachContext && hasDocument);
        const bool changed=selectionRow->isHidden()==selected;
        selectionRow->setVisible(selected);
        if(selected)
            updateLabel(selectionButton,selectedLineLabel()+(open?"   ▴":"   ▾"),open?"收起选区预览":"预览选区",selectionIcon);
        if(changed)updateComposerHeightLimit();
    }
    void setAttachment(bool enabled){
        attachContext=enabled;
        saveTabSettings();
        if(enabled)refreshEditorWatch(true);
        else{
            selectionTimer.stop();
            sourceState={};
            pinnedSelection={};
            selectionFallback=false;
            selectionDismissed=false;
            closeSelectionPreview();
        }
        showSourceState();
        diagnostic();
    }
    void closeSelectionPreview(){
        if(previewFrame->isHidden())return;
        previewFrame->hide();
        previewingDocument=false;
        selectionPreview->clear();
        selectionPreview->setProperty("sourceLength",0);
        updateComposerHeightLimit();
    }
    void displaySourcePreview(const QJsonObject &context,bool document){
        const auto text=context.value("text").toString();
        const int length=context.value("length").toInt();
        previewingDocument=document;
        selectionPreview->setAccessibleName(document?"TeX 当前文稿原文":"TeX 选区原文");
        selectionPreview->setPlainText(text);
        selectionPreview->setProperty("sourceLength",length);
        const int lines=qMin(selectionPreview->blockCount(),8);
        selectionPreview->setFixedHeight(qBound(56,lines*selectionPreview->fontMetrics().lineSpacing()+12,143));
        const bool truncated=length>text.size();
        previewNote->setText(truncated?QString("显示前 %1 个字符，共 %2 个字符").arg(text.size()).arg(length):QString());
        previewNote->setVisible(truncated);
        previewFrame->show();
        showSourceState();
        updateComposerHeightLimit();
        diagnostic();
    }
    void activateDocument(){
        if(!attachContext){setAttachment(true);return;}
        if(!previewFrame->isHidden() && previewingDocument){closeSelectionPreview();showSourceState();diagnostic();return;}
        const auto file=currentFile();
        requestHost("previewDocument",{},[this,file](const QJsonObject &value){
            if(!attachContext || !dock->isVisible() || file!=currentFile())return;
            if(!value.value("ok").toBool()){setStatus(value.value("error").toString(),true);return;}
            const auto actual=value.value("context").toObject();
            if(actual.contains("text"))displaySourcePreview(actual,true);
        });
    }
    void activateSelection(){
        if(!attachContext || selectionDismissed)return;
        if(!previewFrame->isHidden() && !previewingDocument){closeSelectionPreview();showSourceState();diagnostic();return;}
        if(!pinnedSelection.isEmpty()){
            captureSource([this](const QJsonObject &actual,const QString &error){
                if(!error.isEmpty()){setStatus(error,true);return;}
                if(actual.value("scope")=="selection")displaySourcePreview(actual,false);
            });
            return;
        }
        const auto expected=sourceState;
        if(expected.value("scope").toString()!="selection")return;
        requestHost("previewSelection",{},[this,expected](const QJsonObject &value){
            if(!attachContext || selectionDismissed || !dock->isVisible())return;
            if(!value.value("ok").toBool()){setStatus(value.value("error").toString(),true);return;}
            const auto actual=value.value("context").toObject();
            setSourceState(actual);
            if(!sameSource(expected,actual)){
                setStatus("选区已变化，请点标签重新预览。",true);
                return;
            }
            displaySourcePreview(actual,false);
        });
    }
    void scheduleReconnect(){
        if(quitting || !dock->isVisible() || (lastReconnect.isValid() && lastReconnect.elapsed()<30000))return;
        lastReconnect.start();
        reconnectTimer.start(500);
    }
    void ensureConnection(){
        if(quitting || !dock->isVisible() || ready || connecting || backend->stopping)return;
        connecting=true;
        setStatus({});
        backend->call("list",{{"limit",1},{"userInputVersion",1}},[this](const QJsonObject &result,const QString &error){
            connecting=false;
            if(!error.isEmpty()){setStatus(error,true);scheduleReconnect();updateControls();return;}
            reconnectTimer.stop();
            desktopSteers=result.value("followUpMode").toString()!="queue";
            ready=true;populatePicker();
            modelPreferencesChecked=false;
            setStatus({});
            if(!threadId.isEmpty()){
                modelSettingsTurn.clear();
                updateThreadSettings({},true);
                if(displayedThread==threadId){refreshHistory();scheduleDeliveryCheck();}
                else readHistory();
            }
            refreshFollowUpPreference();
            updateControls();
        });
    }
    QString modelConfigDirectory()const{
        if(threadId.isEmpty() && !newProjectCwd.isEmpty())return newProjectCwd;
        const auto file=attachContext?currentFile():QString();
        return file.isEmpty()?config.value("applicationRoot").toString():QFileInfo(file).absolutePath();
    }
    void refreshFollowUpPreference(){
        if(!ready || !dock->isVisible())return;
        const auto cwd=modelConfigDirectory();
        backend->call("preferences",{{"cwd",cwd}},[this,cwd](const QJsonObject &result,const QString &error){
            if(error.isEmpty() && result.contains("followUpMode")){
                desktopSteers=result.value("followUpMode").toString()!="queue";
                updateControls();
            }
            if(cwd!=modelConfigDirectory())return;
            modelPreferencesChecked=true;
            if(error.isEmpty() && result.contains("modelDefaults")){
                const auto settings=result.value("modelDefaults").toObject();
                if(settings.contains("provider") && modelProvider!=settings.value("provider").toString()){
                    modelProvider=settings.value("provider").toString();
                    invalidateModelCatalog();
                }
                configuredModel=settings.value("model").toString();
                configuredEffort=settings.value("effort").toString();
                configuredTier=settings.value("serviceTier").toString();
                refreshSpeedOptions();
                diagnostic();
            }
            if(modelMenu->isVisible())requestModels();
        });
    }
    void populatePicker(){
        setupChatFindKeys();
        if(chatSearchBar && !chatSearchBar->isHidden() && searchView!=conversationView)closeChatSearch();
        refreshTabs();
    }
    void toggleHistory(){
        if(historyDialog && historyDialog->isVisible()){
            historyDialog->hide();
            return;
        }
        if(!historyDialog){
            historyDialog=new QDialog(dock,Qt::Tool);
            historyDialog->setObjectName("codexChatChooser");
            historyDialog->setWindowTitle("选择已有 Codex 对话");
            auto *layout=new QVBoxLayout(historyDialog);
            layout->setContentsMargins(14,14,14,12);
            layout->setSpacing(9);
            projectFilter=new QComboBox(historyDialog);
            projectFilter->setAccessibleName("按 Codex 项目筛选");
            projectFilter->addItem("所有项目");
            historySearch=new QLineEdit(historyDialog);
            historySearch->setPlaceholderText("搜索对话标题");
            historyList=new QListWidget(historyDialog);
            historyList->setItemDelegate(new HistoryDelegate(historyList));
            historyList->setUniformItemSizes(true);
            historyList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            historyList->setAccessibleName("已有对话");
            historySearch->setClearButtonEnabled(true);
            historyStatus=new QLabel(historyDialog);
            historyStatus->setObjectName("codexHistoryStatus");
            historyStatus->setWordWrap(true);
            historyMore=new QPushButton("加载更多对话",historyDialog);
            auto *open=new QPushButton("继续所选对话",historyDialog);
            open->setObjectName("codexOpenSelectedThread");
            open->setEnabled(false);
            connect(historyList,&QListWidget::currentRowChanged,open,[open](int row){open->setEnabled(row>=0);});
            auto *unlink=new QPushButton("解除当前文稿关联",historyDialog);
            unlink->setObjectName("codexUnlinkDocumentThread");
            layout->addWidget(projectFilter);
            layout->addWidget(historySearch);
            layout->addWidget(historyList,1);
            layout->addWidget(historyStatus);
            layout->addWidget(historyMore);
            auto *actions=new QHBoxLayout;
            actions->addWidget(unlink);
            actions->addStretch();
            actions->addWidget(open);
            layout->addLayout(actions);
            connect(historySearch,&QLineEdit::textChanged,this,[this]{invalidateThreadList();searchTimer.start();});
            connect(projectFilter,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{invalidateThreadList();loadThreads();});
            connect(historyMore,&QPushButton::clicked,this,[this]{loadThreads(!listCursor.isEmpty());});
            auto openSelected=[this]{
                auto *item=historyList->currentItem();
                if(!item || !documentViewCanSwitch() || fileKey(currentFile())!=documentKey)return;
                const auto id=item->data(Qt::UserRole).toString();
                const auto name=item->text();
                historyDialog->hide();
                selectThread(id,name);
            };
            connect(open,&QPushButton::clicked,this,openSelected);
            connect(historyList,&QListWidget::itemActivated,this,[openSelected](QListWidgetItem*){openSelected();});
            connect(unlink,&QPushButton::clicked,this,[this]{
                if(documentKey.isEmpty() || !documentViewCanSwitch())return;
                historyDialog->hide();
                openTab({},true);
            });
        }
        historyDialog->findChild<QPushButton*>("codexUnlinkDocumentThread")->setEnabled(!documentKey.isEmpty() && !threadId.isEmpty());
        historyDialog->resize(qBound(384,dock->width(),680),qMin(510,dock->screen()->availableGeometry().height()-60));
        historyDialog->show();
        historySearch->setFocus();
        invalidateThreadList();
        loadThreads();
        backend->call("projects",{},[this](const QJsonObject &result,const QString &error){
            if(!historyDialog || !historyDialog->isVisible())return;
            QSignalBlocker block(projectFilter);
            const auto previous=projectFilter->currentData().toString();
            const bool wasFiltered=projectFilter->currentIndex()>0;
            projectFilter->clear();
            projectFilter->addItem("所有项目");
            if(!error.isEmpty()){
                projectFilter->setToolTip("项目列表不可用。"+error);
                if(wasFiltered){invalidateThreadList();loadThreads();}
                diagnostic();
                return;
            }
            projectFilter->setToolTip({});
            projectFilter->addItem("未归入项目",QString(""));
            rememberProjectNames(result);
            for(const auto &entry:result.value("projects").toArray()){
                const auto project=entry.toObject();
                projectFilter->addItem(project.value("name").toString(),project.value("id").toString());
            }
            if(wasFiltered){
                const int index=projectFilter->findData(previous);
                projectFilter->setCurrentIndex(qMax(0,index));
                if(index<0){invalidateThreadList();loadThreads();}
            }
            for(int i=0;i<historyList->count();++i)updateHistoryRow(historyList->item(i));
            populatePicker();
            diagnostic();
        });
    }
    void invalidateThreadList(){
        ++listRequest;
        historyList->clear();
        listCursor.clear();
        historyMore->hide();
        historyStatus->setText("正在查找对话…");
    }
    void loadThreads(bool more=false){
        if(!historyDialog || !historyDialog->isVisible())return;
        if(more && listCursor.isEmpty())return;
        const auto request=++listRequest;
        QJsonObject params{{"limit",60},{"search",historySearch->text().trimmed()}};
        if(projectFilter->currentIndex()>0)params.insert("projectId",projectFilter->currentData().toString());
        if(more)params.insert("cursor",listCursor);
        historyMore->setEnabled(false);
        historyStatus->setText("正在加载对话…");
        const bool searching=!params.value("search").toString().isEmpty();
        const bool filtered=params.contains("projectId");
        backend->call("list",params,[this,request,more,searching,filtered](const QJsonObject &result,const QString &error){
            if(request!=listRequest || !historyDialog->isVisible())return;
            historyMore->setEnabled(true);
            if(!error.isEmpty()){
                historyStatus->setText("读取对话失败。"+error);
                historyMore->setText("重试");
                historyMore->show();
                diagnostic();
                return;
            }
            if(!more)historyList->clear();
            for(const auto &entry:result.value("threads").toArray()){
                const auto row=entry.toObject();
                auto *item=new QListWidgetItem(row.value("title").toString(),historyList);
                item->setData(Qt::UserRole,row.value("id").toString());
                item->setData(HistoryDelegate::Info,row);
                updateHistoryRow(item);
            }
            populatePicker();
            listCursor=result.value("nextCursor").toString();
            historyMore->setText("加载更多对话");
            historyMore->setVisible(!listCursor.isEmpty());
            if(historyList->count())historyStatus->setText("双击对话，或选中后继续。");
            else if(searching)historyStatus->setText("没有匹配的对话标题。");
            else if(filtered)historyStatus->setText("该项目暂无对话。");
            else historyStatus->setText("暂无已有对话。");
            diagnostic();
        });
    }
    void chooseNewProject(){
        if(!documentViewCanSwitch())return;
        const auto view=conversationView;
        backend->call("projects",{},[this,view](const QJsonObject &result,const QString &error){
            if(view!=conversationView || !dock->isVisible() || !documentViewCanSwitch())return;
            auto *menu=new QMenu(newButton);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->setObjectName("codexNewProjectMenu");
            menu->addAction("选择已有对话…",this,[this,view]{
                if(view==conversationView && fileKey(currentFile())==documentKey)toggleHistory();
            })->setObjectName("codexChooseExisting");
            if(!closedTabs.isEmpty())menu->addAction("重新打开关闭的标签",this,[this,view]{
                if(view==conversationView)reopenTab();
            });
            menu->addSeparator();
            menu->addAction("不归入项目",this,[this,view]{if(view==conversationView && fileKey(currentFile())==documentKey)newConversation();});
            if(!error.isEmpty()){
                auto *unavailable=menu->addAction("无法读取本机 Codex 项目");
                unavailable->setEnabled(false);
                unavailable->setToolTip(error);
            }
            for(const auto &entry:result.value("projects").toArray()){
                const auto project=entry.toObject();
                const auto name=project.value("name").toString();
                const auto id=project.value("id").toString();
                const auto root=project.value("roots").toArray().at(0).toString();
                auto *action=menu->addAction(name,this,[this,view,id,name,root]{
                    if(view==conversationView && fileKey(currentFile())==documentKey)newConversation(id,name,root);
                });
                action->setData(id);
            }
            menu->popup(newButton->mapToGlobal(QPoint(0,newButton->height())));
            diagnostic();
        });
    }
    #include "history_window.inc"
    void clearMessages(){
        resetHistoryWindow();preservingHistoryScroll=false;
        visibleReceipts.clear();
        waitingBubble.clear();
        messageItems.clear();turnActivities.clear();pendingUser=nullptr;
        while(messageLayout->count()>3){auto *item=messageLayout->takeAt(2);delete item->widget();delete item;}
        welcome->show();olderButton->hide();historyCursor.clear();
        displayedThread.clear();historyRevision.clear();latestHistoryTurn.clear();
    }
    MessageWidget *addMessage(const QString &role,const QString &text,const QString &id,const QJsonObject &snapshot={},bool prepend=false,int imageCount=0,bool completed=false){
        welcome->hide();auto *message=new MessageWidget(role,text,snapshot,messageInk,chatTextFont(),imageCount,messageBody,completed);message->itemId=id;
        message->setAttribute(Qt::WA_StyledBackground,true);
        messageLayout->insertWidget(prepend?2:messageLayout->count()-1,message);
        if(!id.isEmpty())messageItems.insert(id,message);
        connect(message,&MessageWidget::reviewRequested,this,[this,message](const QString &code,const QJsonObject &context){
            showReview(code,context,message);
        });
        connect(message,&MessageWidget::editDiffRequested,this,[this,message]{
            const auto receipt=receiptForMessage(message);
            if(!receipt.isEmpty())showDiff(receipt.value("file").toString(),receipt.value("hunks").toArray(),true);
        });
        connect(message,&MessageWidget::editLocateRequested,this,[this,message]{
            const auto receipt=receiptForMessage(message);
            const auto hunks=receipt.value("hunks").toArray();
            if(!hunks.isEmpty())locateEdit(receipt.value("file").toString(),hunks.first().toObject(),true,message);
        });
        connect(message,&MessageWidget::editUndoRequested,this,[this,message]{undoEdit(message);});
        connect(message,&MessageWidget::buildLocateRequested,this,[this,message]{locateBuildError(message);});
        connect(message,&MessageWidget::buildLogRequested,this,[this,message]{
            showBuildLog(receiptForMessage(message).value("build").toObject().value("log").toString());
        });
        connect(message,&MessageWidget::buildRetryRequested,this,[this,message]{
            retryBuild(editResultKey(message));
        });
        connect(message,&MessageWidget::retryRequested,this,[this,message]{
            if(busy || otherTurnRunning || pendingUser || !outgoing.isEmpty() || !ready || loadingHistory || followUpPending ||
               threadReserved(threadId) || !attachContext || fileKey(currentFile())!=documentKey)return;
            if(message->retryRequest.isEmpty() || message->snapshot.value("file").toString()!=currentFile()){
                setStatus("请先切回这份修改所对应的文稿。",true);return;
            }
            const auto request=message->retryRequest;
            busy=true;cancelRequested=false;replyPhase=ReplyPhase::Preparing;updateControls();
            const auto key=editResultKey(message);
            captureSource([this,request,key,guard=QPointer<MessageWidget>(message)](const QJsonObject &snapshot,const QString &error){
                if(!error.isEmpty() || cancelRequested){
                    busy=false;cancelRequested=false;replyPhase=ReplyPhase::Idle;
                    setStatus(error.isEmpty()?"已取消重试，草稿保留。":error,!error.isEmpty());updateControls();return;
                }
                if(!guard || editResultKey(guard)!=key || snapshot.value("file").toString()!=currentFile() ||
                   fileKey(currentFile())!=documentKey){
                    busy=false;replyPhase=ReplyPhase::Idle;
                    setStatus("文稿或对话已切换，请回到原文稿重试。",true);updateControls();return;
                }
                const auto receipt=readEditReceipt(key);
                if(receipt.value("state")=="failed" && receipt.contains("verifiedSource")){
                    // Only an explicit retry of a verified conflict can reuse a plan.
                    // Other edits elsewhere need not be undone to recover its targets.
                    const auto plan=texstudioEdit(guard->text);
                    const auto targets=receipt.value("verifiedTargets").toString();
                    if(plan.value("action")=="apply" &&
                       (receipt.value("verifiedSource")==EditOrigin::retryDigest(snapshot) ||
                        (!targets.isEmpty() && targets==EditorPlan::retryTargets(plan,snapshot)))){
                        auto source=snapshot;
                        if(receipt.value("wholeDocument").toBool())source.insert("editDocument",true);
                        busy=false;replyPhase=ReplyPhase::Idle;
                        lastEditDetail.clear();lastEditFailed=false;
                        prepareVerifiedEdit(guard,plan,source);
                        updateControls();return;
                    }
                }
                const auto selectionError=modelSelectionError(request);
                if(!selectionError.isEmpty()){
                    busy=false;replyPhase=ReplyPhase::Idle;
                    setStatus(selectionError,true);updateControls();return;
                }
                outgoing={{"text",request.value("text")},{"images",request.value("images")},
                          {"threadId",threadId},{"previousTurn",latestHistoryTurn},{"state","sending"}};
                persistOutgoing();beginTurn(snapshot,request);
            });
        });
        connect(message,&MessageWidget::rendered,this,[this]{scrollBottom();});
        return message;
    }
    void scrollBottom(){
        if(!stickToBottom || preservingHistoryScroll || tailScrollPending)return;
        tailScrollPending=true;
        QTimer::singleShot(0,this,[this]{
            tailScrollPending=false;
            if(!stickToBottom || preservingHistoryScroll)return;
            scrolling=true;
            auto *bar=scroll->verticalScrollBar();
            bar->setValue(bar->maximum());
            scrolling=false;
        });
    }
    void stopIfHidden(){
        if(!dock->isVisible() && !busy && !pendingUser && !followUpPending && backgroundTurns.isEmpty() && waitingTurns.isEmpty() &&
           writingThreads.isEmpty() && !projectUndoRunning){
            ready=false;
            backend->stop();
        }
    }
    void recordBackgroundDelivery(const BackgroundTurn &state,const QString &clientId,bool confirmed){
        if(clientId.isEmpty() || state.thread.isEmpty())return;
        const auto key="outgoing/"+(state.document.isEmpty()?state.thread:state.document+"-"+state.thread);
        auto entry=QJsonDocument::fromJson(preferences->value(key).toByteArray()).object();
        const bool sameView=threadId==state.thread && documentKey==state.document;
        if(confirmed){
            if(entry.value("clientMessageId")!=clientId)return;
            entry={};
            preferences->remove(key);
        }else{
            if(!entry.isEmpty() && entry.value("clientMessageId")!=clientId)return;
            entry={{"clientMessageId",clientId},{"threadId",state.thread},{"turnId",state.turn},{"state","uncertain"},
                   {"text",state.request.value("text")},{"images",state.request.value("images")}};
            preferences->setValue(key,QJsonDocument(entry).toJson(QJsonDocument::Compact));
            if(!state.token.isEmpty())unconfirmedEdits.insert(clientId,state);
        }
        preferences->sync();
        if(sameView){
            outgoing=entry;
            scheduleDeliveryCheck();
        }
    }
    bool documentViewCanSwitch()const{
        const bool waiting=busy && pendingUser && !activeClientId.isEmpty() && replyPhase==ReplyPhase::Sending;
        return !followUpPending && (waiting || (!pendingUser && (!busy || replyPhase==ReplyPhase::Generating)));
    }
    BackgroundTurn currentTurn()const{
        return {threadId,activeTurnId,documentKey,cancelRequested?QString():editorEditToken,
                liveContext,editRequest,desktopQueueTurn,cancelRequested,activeClientId,{}, {},editOrigin};
    }
    void parkTurn(){
        if(!busy)return;
        auto state=currentTurn();
        if(pendingUser){
            state.awaiting=outgoing.value("clientMessageId").toString();
            state.turn=outgoing.value("turnId").toString();
        }
        for(const auto *message:std::as_const(messageItems))
            if(message->role=="assistant" && !message->final && message->turnId==state.turn)
                state.partials.insert(message->itemId,message->text);
        rememberPriorPlans(state);
        storeBackground(state,draftKey());
        activeClientId.clear();
        busy=false;
        desktopQueueTurn=false;
        cancelRequested=false;
        activeTurnId.clear();
        editorEditToken.clear();
        editCompletedTurn.clear();
    }
    void resumeParkedTurn(){
        const auto it=backgroundTurns.find(threadId);
        if(it==backgroundTurns.end() || it->document!=documentKey || !it->terminal.isEmpty() || !it->awaiting.isEmpty())return;
        const auto state=it.value();
        backgroundTurns.erase(it);
        liveContext=state.context;
        editOrigin=state.origin;
        editRequest=state.request;
        editorEditToken=state.token;
        cancelRequested=state.cancelled;
        desktopQueueTurn=state.desktop;
        activeTurnId=state.turn;
        activeClientId=state.clientId;
        busy=true;otherTurnRunning=false;
        replyPhase=state.awaiting.isEmpty()?ReplyPhase::Generating:ReplyPhase::Sending;
        if(!state.awaiting.isEmpty() && !outgoing.isEmpty()){
            if(!state.turn.isEmpty()){
                for(auto *message:std::as_const(messageItems))
                    if(message->role=="user" && message->turnId==state.turn && message->text==state.request.value("text").toString()){
                        pendingUser=message;break;
                    }
            }
            if(!pendingUser)makePendingMessage(state.request);
            pendingUser->setDeliveryStatus("已送达，等待开始");
        }
        for(auto i=state.partials.cbegin();i!=state.partials.cend();++i){
            auto *message=messageItems.value(i.key());
            if(!message){
                message=addMessage("assistant","",i.key());
                message->turnId=state.turn;
                message->awaitingHistoryId=true;
            }
            if(message->text.size()<=i.value().size())message->updateText(i.value(),false);
        }
    }
    void resetConversationView(){
        ++conversationView;
        editOrigin={};
        liveContext={};editRequest={};
        activeClientId.clear();activeTurnId.clear();editorEditToken.clear();editCompletedTurn.clear();
        deliveryTimer.stop();deliveryChecks=0;
        desktopQueueTurn=false;
        setContextUsage({},{});
        previousModelContextTurn.clear();
        loadingHistory=false;
        otherTurnRunning=false;
        cancelRequested=false;
        replyPhase=ReplyPhase::Idle;
        modelMenu->hide();
        modelSettingsTurn.clear();
        updateThreadSettings({{"model",QString()},{"effort",QString()}},true);
        pages->setCurrentIndex(0);
        clearShownEdit();
        lastEditDetail.clear();
        lastEditFailed=false;
        clearMessages();
        populatePicker();
        loadFollowUps();
        loadDraft();
        setStatus({});
        refreshSpeedOptions();
        refreshFollowUpPreference();
        updateControls();
        if(ready && !threadId.isEmpty())readHistory();
    }
    void syncDocumentConversation(const QString &file){
        const auto key=fileKey(file);
        if(key==documentKey || !documentViewCanSwitch())return;
        saveDraft();
        parkTurn();
        if(historyDialog)historyDialog->hide();
        documentKey=key;
        const auto prefix=bindingKey();
        threadId=preferences->value(prefix+"/id").toString();
        title=preferences->value(prefix+"/title").toString();
        newProjectId=preferences->value(prefix+"/projectId").toString();
        newProjectName=preferences->value(prefix+"/projectName").toString();
        newProjectCwd=preferences->value(prefix+"/projectCwd").toString();
        loadTabBinding();
        resetConversationView();
        scheduleDocumentEdits();
    }
    void newConversation(const QString &projectId={},const QString &projectName={},const QString &projectCwd={}){
        openTab({{"projectId",projectId},{"projectName",projectName},{"projectCwd",projectCwd}});
    }
    void selectThread(const QString &id,const QString &name){
        if(!documentViewCanSwitch() || id.isEmpty() || id==threadId)return;
        openTab({{"id",id},{"title",name}});
    }
    QString messageKey(const QString &id,const QString &turn) const {
        return turn.isEmpty()?id:turn+"/"+id;
    }
    void mergeActivity(const QString &turn,const QString &id,const QString &text,const QJsonValue &duration={},bool prepend=false){
        if(turn.isEmpty() || text.isEmpty())return;
        if(auto *old=messageItems.take(id)){
            messageLayout->removeWidget(old);
            old->deleteLater();
        }
        auto *activity=turnActivities.value(turn,nullptr);
        if(!activity){
            welcome->hide();
            activity=new TurnActivity(messageBody);
            int index=prepend?2:messageLayout->count()-1;
            if(!prepend){
                for(auto *message:std::as_const(messageItems))
                    if(message->turnId==turn && message->role=="assistant")
                        index=qMin(index,messageLayout->indexOf(message));
            }
            messageLayout->insertWidget(index,activity);
            turnActivities.insert(turn,activity);
        }
        activity->setNote(id,text,prepend);
        activity->setDuration(duration);
    }
    void mergeHistoryMessage(const QJsonObject &entry,bool prepend){
        const auto turn=entry.value("turnId").toString();
        const auto id=messageKey(entry.value("id").toString(),turn);
        const auto role=entry.value("role").toString();
        const auto text=entry.value("text").toString();
        const auto phase=entry.value("phase").toString();
        if(role=="assistant" && phase=="commentary"){
            mergeActivity(turn,id,text,entry.value("durationMs"),prepend);
            return;
        }
        const int imageCount=entry.value("imageCount").toInt();
        auto *message=messageItems.value(id,nullptr);
        if(!message && !turn.isEmpty()){
            for(auto *candidate:std::as_const(messageItems)){
                if(candidate->awaitingHistoryId && candidate->role==role && candidate->turnId==turn &&
                   candidate->text==text && candidate->imageCount==imageCount){
                    message=candidate;
                    break;
                }
            }
            if(message){
                messageItems.remove(message->itemId);
                message->itemId=id;
                messageItems.insert(id,message);
            }
        }
        if(!message)message=addMessage(role,text,id,{},prepend,imageCount,true);
        message->turnId=turn;
        message->phase=phase;
        message->awaitingHistoryId=false;
        if(!message->final || message->text!=text || message->imageCount!=imageCount){
            message->imageCount=imageCount;message->updateText(text,true);
        }
        if(role=="assistant"){
            const auto key=editResultKey(message);
            visibleReceipts.insert(key,message);
            auto saved=inspectProjectReceipt(key,readEditReceipt(key));
            if(saved.value("state")=="saved")watchMixedSource(saved.value("file").toString());
            if(saved.isEmpty() && message->reviewEdits.isEmpty()){
                if(const auto *preview=pendingPreviews.object(key);preview &&
                   fileKey(preview->context.value("file").toString())==documentKey){
                    message->retryRequest=preview->request;
                    message->setReviewSuggestion(preview->revised,preview->context,preview->patches);
                }
            }
            if(!saved.isEmpty()){
                auto build=saved.value("build").toObject();
                const auto buildState=build.value("state").toString();
                if((buildState=="running" || buildState=="queued") && !editorBuild->contains(key)){
                    build.insert("state","failed");
                    build.insert("detail","上次退出前未收到编译结果，可重新编译。");
                    saved.insert("build",build);
                    persistEditReceipt(key,saved);
                }
                showReceipt(message,key,saved);
                trackEditSave(key,saved,true);
            }
        }
    }
    void readHistory(bool earlier=false,bool keepStatus=false){
        if(threadId.isEmpty() || loadingHistory)return;
        if(earlier && !earlierTurns.isEmpty()){loadBufferedHistory();return;}
        if(earlier && historyCursor.isEmpty())return;
        const auto id=threadId;
        const auto view=conversationView;
        loadingHistory=true;
        updateOlderButton();
        updateControls();
        QJsonObject params{{"threadId",id}};
        if(earlier)params.insert("cursor",historyCursor);
        else params.insert("contextUsage",true);
        backend->call("read",params,[this,id,view,earlier,keepStatus](const QJsonObject &result,const QString &error){
            if(view!=conversationView || id!=threadId)return;
            loadingHistory=false;
            updateOlderButton();
            if(!error.isEmpty()){
                if(!earlier)resumeParkedTurn();
                setStatus(error,true);updateControls();return;
            }
            if(!earlier){
                updateThreadSettings(result,result.value("latestTurn").toString()!=modelSettingsTurn);
                updateHistoryContextUsage(result);
            }
            if(!earlier)rememberChatProject(id,result);
            title=result.value("title").toString(title);saveConversation();populatePicker();
            auto messages=result.value("messages").toArray();
            if(earlier){
                for(const auto &group:historyGroups(messages))archiveTurn(group);
                loadBufferedHistory();
            }else{
                clearMessages();
                appendHistory(messages,true);
                displayedThread=id;
                historyRevision=result.value("revision").toString();
                updateOtherTurn(result.value("latestTurn").toString(),result.value("latestTurnStatus").toString());
                resumeParkedTurn();
                syncHistoryQuestions(result);
            }
            historyCursor=result.value("nextCursor").toString();updateOlderButton();
            if(!earlier){stickToBottom=true;scrollBottom();}
            if(!keepStatus)setStatus({});
            if(!earlier && !busy){offerDeferredEdit();scheduleDeliveryCheck();}
            updateControls();
            scheduleQueuedSend();
        });
    }
    void refreshHistory(){
        if(!dock->isVisible() || !ready || busy || pendingUser || loadingHistory || refreshingHistory || followUpPending ||
           threadId.isEmpty() || displayedThread!=threadId)return;
        const auto id=threadId;
        const auto view=conversationView;
        refreshingHistory=true;
        const QJsonObject params{{"threadId",id},{"revision",historyRevision},{"afterTurn",latestHistoryTurn},{"contextUsage",true}};
        backend->call("read",params,[this,id,view](const QJsonObject &result,const QString &error){
            refreshingHistory=false;
            if(!error.isEmpty() || !dock->isVisible() ||
               view!=conversationView || id!=threadId || busy || pendingUser || loadingHistory || followUpPending)return;
            const auto latest=result.value("latestTurn").toString();
            updateThreadSettings(result,!latest.isEmpty() && latest!=modelSettingsTurn);
            updateHistoryContextUsage(result);
            if(result.value("unchanged").toBool()){scheduleQueuedSend();return;}
            const bool reset=result.value("reset").toBool();
            auto *bar=scroll->verticalScrollBar();
            const int previousPosition=bar->value();
            const bool keepReadingPosition=!reset && !stickToBottom;
            preservingHistoryScroll=keepReadingPosition;
            if(reset){
                clearMessages();
                historyCursor=result.value("nextCursor").toString();
            }
            appendHistory(result.value("messages").toArray(),reset);
            displayedThread=id;
            historyRevision=result.value("revision").toString();
            updateOtherTurn(latest,result.value("latestTurnStatus").toString());
            syncHistoryQuestions(result);
            offerDeferredEdit();
            updateControls();scheduleQueuedSend();
            if(keepReadingPosition){
                // The layout can adjust the scrollbar while the new messages are sized.
                bar->setValue(previousPosition);
                QTimer::singleShot(0,this,[this,view,previousPosition]{
                    if(view==conversationView && !stickToBottom)
                        scroll->verticalScrollBar()->setValue(previousPosition);
                    preservingHistoryScroll=false;
                    updateJumpLatest();
                });
            }
            diagnostic();
        });
    }
    void findHost(){
        if(hostAction)return;
        const QString name=config.value("hostMacroName").toString("Codex Sidebar Host");
        for(auto *action:window->findChildren<QAction*>())if(action->text()==name){hostAction=action;return;}
    }
    void requestHost(const QString &op,const QJsonObject &params,std::function<void(const QJsonObject&)> callback){
        if(quitting || QCoreApplication::closingDown())return;
        findHost();if(!hostAction || !channel){callback({{"ok",false},{"error","当前文稿接口未加载，请正常重开 TeXstudio 一次。"}});return;}
        if(hostCallback){
            callback({{"ok",false},{"error","正在读取文稿，请稍后重试。"}});
            return;
        }
        hostRequestId=QString::number(++hostCounter);hostCallback=std::move(callback);
        const QString expected=hostRequestId;
        QJsonObject request=params;request.insert("requestId",hostRequestId);request.insert("op",op);
        channel->setStatusTip(QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
        {
            QScopedValueRollback<bool> running(runningHostMacro,true);
            QPointer<QAbstractScrollArea> edited=op=="apply"?qobject_cast<QAbstractScrollArea*>(currentTeXEditor()):nullptr;
            const QPoint scrollBefore=edited?QPoint(edited->horizontalScrollBar()->value(),edited->verticalScrollBar()->value()):QPoint();
            hostAction->trigger();
            if(edited){
                edited->horizontalScrollBar()->setValue(scrollBefore.x());
                edited->verticalScrollBar()->setValue(scrollBefore.y());
            }
        }
        hostResponse();
        if(hostRequestId!=expected)return;
        QTimer::singleShot(1500,this,[this,expected]{
            if(hostRequestId!=expected || !hostCallback)return;
            auto callback=std::move(hostCallback);
            hostCallback={};
            hostRequestId.clear();
            channel->setStatusTip({});
            channel->setToolTip({});
            callback({{"ok",false},{"error","暂时无法读取当前编辑器，请重新选择文稿后重试。"}});
        });
    }
    void hostResponse(){
        // Let the script return before a callback can start a macro that replaces its engine.
        if(runningHostMacro || quitting)return;
        if(!channel || channel->toolTip().isEmpty())return;
        auto response=QJsonDocument::fromJson(channel->toolTip().toUtf8()).object();
        if(response.value("requestId").toString()!=hostRequestId || !hostCallback)return;
        auto callback=std::move(hostCallback);hostCallback={};hostRequestId.clear();channel->setToolTip({});channel->setStatusTip({});callback(response);
    }
    static bool isTex(const QString &file){
        return QFileInfo(file).suffix().compare("tex",Qt::CaseInsensitive)==0;
    }
    QJsonObject draftRequest()const{
        const auto text=composer->toPlainText();
        QJsonObject request{{"text",text}};
        if(!modelId.isEmpty())request.insert("model",modelId);
        if(!effortId.isEmpty())request.insert("effort",effortId);
        if(!serviceTier.isEmpty())request.insert("serviceTier",serviceTier);
        if(!draftImages.isEmpty())request.insert("images",QJsonArray::fromStringList(draftImages));
        return request;
    }
    QString modelSelectionError(const QJsonObject &request)const{
        if(!modelsLoaded)return {};
        const auto id=request.value("model").toString();
        const auto selected=modelEntry(id.isEmpty()?effectiveModel():id);
        if(!id.isEmpty() && selected.isEmpty())return unavailableModel;
        const auto effort=request.value("effort").toString();
        if(!effort.isEmpty() && !selected.isEmpty() &&
           !selected.value("efforts").toArray().contains(effort))return unavailableEffort;
        const auto speed=request.value("serviceTier").toString();
        if(!speed.isEmpty() && speed!="default" && !selected.isEmpty()){
            for(const auto &value:selected.value("serviceTiers").toArray())
                if(value.toObject().value("id").toString()==speed)return {};
            return unavailableSpeed;
        }
        return {};
    }
    void captureSource(std::function<void(const QJsonObject&,const QString&)> callback){
        if(!attachContext){callback({},{});return;}
        const auto expected=sourceState;
        const bool dismissed=selectionDismissed;
        const bool hasPreview=!previewFrame->isHidden() && !previewingDocument;
        const auto previewText=hasPreview?selectionPreview->toPlainText():QString();
        const int previewLength=hasPreview?selectionPreview->property("sourceLength").toInt():0;
        const auto view=conversationView;
        requestHost("capture",{{"includeProject",true}},[this,view,expected,dismissed,hasPreview,previewText,previewLength,callback=std::move(callback)](const QJsonObject &value){
            if(!value.value("ok").toBool()){callback({},value.value("error").toString());return;}
            if(!attachContext || view!=conversationView){
                callback({},"附件已变化，请核对后重新发送。");return;
            }
            auto actual=value.value("context").toObject();
            if(!sameCaptureDocument(expected,actual)){
                callback({},"当前文稿已切换，未发送其他文稿的内容。");return;
            }
            if(actual.value("scope")=="document" && actual.value("text").toString().isEmpty() &&
               isTex(currentFile()) && QFileInfo(currentFile()).size()>0){
                callback({},"编辑器当前显示空文稿，磁盘文件仍有内容。为避免误改，请在正文加载后重试。");return;
            }
            const bool changed=!expected.isEmpty() && !sameSource(expected,actual);
            bool stale=selectionFallback || (dismissed!=selectionDismissed);
            if(!pinnedSelection.isEmpty()){
                auto resolved=actual;
                if(!changed && !stale && resolveTabSelection(pinnedSelection,resolved)){
                    callback(resolved,{});return;
                }
                stale=true;
            }
            const auto text=actual.value("text").toString();
            stale=stale || (changed && expected.value("scope")=="selection") ||
                (hasPreview && (text.size()!=previewLength || !text.startsWith(previewText))) ||
                (actual.value("scope")=="selection" && actual.contains("document") &&
                 selectionOffsetIn(actual,actual.value("document").toString())<0);
            setSourceState(actual);
            if(stale || (selectionDismissed && actual.value("scope")=="selection")){
                if(stale)dropStaleSelection();
                const auto error=useLatestDocument(actual,stale);
                if(!error.isEmpty()){callback({},error);return;}
            }
            callback(actual,{});
        });
    }
    void submitComposer(bool alternate=false){
        if(fileKey(currentFile())!=documentKey){
            refreshEditorWatch(true);
            return;
        }
        if(!hasDraft() || backgroundTurns.contains(threadId) || waitingOnThread(threadId) || writingThreads.contains(threadId) || !outgoing.isEmpty())return;
        if(alternate){queueDraft();return;}
        if(busy || otherTurnRunning){steer();return;}
        if(composerCollapsed || pendingUser || !ready || loadingHistory || followUpPending)return;
        const auto request=draftRequest();
        const auto selectionError=modelSelectionError(request);
        if(!selectionError.isEmpty()){
            saveDraft();setStatus(selectionError,true);return;
        }
        activeTurnId.clear();cancelRequested=false;busy=true;
        replyPhase=ReplyPhase::Preparing;
        takeOutgoing(request);
        setStatus({});
        updateControls();
        captureSource([this,request](const QJsonObject &snapshot,const QString &error){
            if(cancelRequested || !error.isEmpty()){
                busy=false;replyPhase=cancelRequested?ReplyPhase::Stopped:ReplyPhase::Idle;
                cancelRequested=false;
                failOutgoing(true);
                setStatus(error.isEmpty()?"发送已取消，原消息已保留。":error,!error.isEmpty());updateControls();
                stopIfHidden();
                return;
            }
            beginTurn(snapshot,request);
        });
    }
    void queueDraft(){
        if(!canQueueDraft() || !hasDraft())return;
        if(followUps.size()>=10){setStatus("已有 10 条待发送消息，当前草稿已保留。",true);return;}
        const auto request=draftRequest();
        followUpPending=true;
        takeOutgoing(request);
        updateControls();
        captureSource([this,request](QJsonObject snapshot,const QString &error){
            followUpPending=false;
            if(!error.isEmpty()){
                failOutgoing(true);
                setStatus(error,true);
                updateControls();
                return;
            }
            if(snapshot.value("scope").toString()=="document" || !isTex(snapshot.value("file").toString()))
                snapshot.remove("document");
            followUps.append(QJsonObject{{"request",request},{"snapshot",snapshot}});
            removePendingMessage();
            outgoing={};
            preferences->remove("outgoing/"+draftKey());
            saveFollowUps();
            setStatus({});
            updateControls();
            scheduleQueuedSend();
            stopIfHidden();
        });
    }
    void steer(){
        if(!canSteer() || !hasDraft())return;
        const auto request=draftRequest();
        const auto turn=controlledTurn();
        const auto savedToken=editorEditToken;
        const auto savedRequest=editRequest;
        const auto prior=QSharedPointer<EditOrigin>::create(editOrigin);
        awaitingSteerOrigin=prior;
        if(!editorEditToken.isEmpty()){
            editOrigin.supersede();
            editOrigin.cancelledByUser=EditOrigin::cancelsEdit(request.value("text").toString());
            auto superseded=editRequest.value("supersededEditorTokens").toArray();
            superseded.append(editorEditToken);
            editRequest.insert("supersededEditorTokens",superseded);
            editorEditToken=QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        followUpPending=true;
        takeOutgoing(request);
        outgoing.insert("state","sending");
        outgoing.insert("expectedTurn",turn);
        persistOutgoing();
        updateControls();
        const auto correctionId=outgoing.value("clientMessageId").toString();
        backend->call("steer",{{"text",request.value("text")},{"threadId",threadId},
                              {"turnId",turn},{"images",request.value("images")},
                              {"projectClient",liveContext.value("projectClient")},{"projectFilesVersion",2},
                              {"bindEditorPlan",true},
                              {"editorEditToken",editorEditToken},
                              {"clientMessageId",correctionId}},
            [this,turn,request,correctionId,prior,savedToken,savedRequest](const QJsonObject &result,const QString &error){
                awaitingSteerOrigin.reset();
                followUpPending=false;
                const auto project=result.value("projectSteer").toString();
                const bool sameGrant=project=="kept" && prior->confirmed && prior->thread==threadId &&
                    prior->turn==turn && prior->client==activeClientId && prior->document==documentKey &&
                    !savedToken.isEmpty() && !editorEditToken.isEmpty() && !cancelRequested;
                if(error.isEmpty() && result.value("turnId")==turn &&
                   result.value("threadId").toString(threadId)==threadId &&
                   result.value("clientMessageId").toString(correctionId)==correctionId){
                    acceptPendingMessage(turn);
                    if(sameGrant)editOrigin.setProjectPolicy(result.value("projectPolicy").toObject(prior->projectPolicy));
                    if(project=="changed" || project=="cancelled" || project=="uncertain"){
                        editOrigin.cancelledByUser=true;
                        setStatus(project=="changed"?"目标文件已变化，旧方案已停止。请新一轮指定要写入的文件。":
                            project=="cancelled"?"已停止本轮写入。":"送达未确认，已暂停写入。");
                    }else setStatus("引导已送达当前回复。");
                    if(!editorEditToken.isEmpty() && !request.value("text").toString().trimmed().isEmpty())
                        editRequest.insert("text",editRequest.value("text").toString()+"\n\n本轮纠正："+request.value("text").toString());
                    if(editCompletedTurn==turn)applyEditorResponse(turn);
                }else{
                    const bool rejected=result.value("delivery")=="rejected";
                    const auto reason=result.value("steerReason").toString();
                    const bool resume=rejected && sameGrant && !EditOrigin::cancelsEdit(request.value("text").toString());
                    if(resume){
                        // A refusal must preserve the original reply, including
                        // any final item that arrived before the rejection.
                        editOrigin=*prior;editorEditToken=savedToken;editRequest=savedRequest;
                    }else{editorEditToken.clear();editCompletedTurn.clear();}
                    failOutgoing(rejected);
                    if(reason=="desktopOwner" || reason=="turnEnded"){
                        if(controlledTurn()==turn){
                            setStatus(reason=="desktopOwner"?error+" 本轮结束后可在这里发送。":QString("上一轮已结束，正在同步。"));
                            feedbackStatusTurn=turn;feedbackStatusReason=reason;
                        }else setStatus(generatingReply()?QString("上一轮已结束，反馈和附件已保留。"):feedbackReadyStatus());
                        if(reason=="turnEnded" && !busy)historyRevision.clear();
                    }else setStatus(rejected?error:QString("未确认引导送达。请先核对原对话。"),true);
                    if(resume && editCompletedTurn==turn)applyEditorResponse(turn);
                    if(!rejected)QTimer::singleShot(0,this,&SidebarController::checkOutgoingHistory);
                }
                saveDraft();
                preferences->sync();
                updateControls();
                if(!busy && !pendingUser){
                    if(dock->isVisible())refreshHistory();
                    else stopIfHidden();
                }
                scheduleQueuedSend();
            });
    }
    void beginTurn(const QJsonObject &snapshot,QJsonObject params,bool fromQueue=false,bool reserved=false){
        expandedHistory=false;
        forgetQuestions(threadId);
        tabResults.remove(editKey());
        if(tabResults.size()>=256){
            QSet<QString> visible;
            for(int i=0;i<tabCount();++i)visible.insert(documentKey+"/"+tabAt(i).value("id").toString());
            for(auto it=tabResults.begin();it!=tabResults.end();)
                if(visible.contains(it.key()))++it;else it=tabResults.erase(it);
        }
        deliveryChecks=0;
        editOrigin={};
        deliveryTimer.stop();
        activeTurnId.clear();cancelRequested=false;otherTurnRunning=false;busy=true;
        desktopQueueTurn=false;
        replyPhase=ReplyPhase::Sending;
        if(!lastError.isEmpty())setStatus({});
        lastEditDetail.clear();
        lastEditFailed=false;
        editorEditToken.clear();
        editCompletedTurn.clear();
        const auto text=params.value("text").toString();
        params.remove("supersededEditorTokens");
        editRequest=params;
        editRequest.remove("questionSource");
        liveContext=snapshot;stickToBottom=true;
        // Local only. A queued request retains the capture time of its first submission.
        if(!reserved || !liveContext.contains("_saveSerial"))
            liveContext.insert("_saveSerial",saveSerial);
        QJsonValue queuedEntry;
        if(fromQueue){
            queuedEntry=followUps.takeAt(0);
            outgoing={{"text",params.value("text")},{"images",params.value("images")},
                      {"threadId",threadId},{"previousTurn",latestHistoryTurn},{"state","sending"}};
            preferences->setValue("outgoing/"+draftKey(),QJsonDocument(outgoing).toJson(QJsonDocument::Compact));
            saveFollowUps();
        }
        if(!pendingUser)makePendingMessage(params);
        if(!outgoing.isEmpty()){
            if(!outgoing.contains("clientMessageId"))
                outgoing.insert("clientMessageId",QUuid::createUuid().toString(QUuid::WithoutBraces));
            outgoing.insert("state","sending");
            persistOutgoing();
            params.insert("clientMessageId",outgoing.value("clientMessageId"));
        }
        params.insert("threadId",threadId);
        if(threadId.isEmpty() && !newProjectId.isEmpty()){
            params.insert("projectId",newProjectId);
            params.insert("projectCwd",newProjectCwd);
        }
        // Rebuild edit authority from the live attachment, never from a stored request.
        for(const auto *key:{"directEdit","editorEditToken","bindEditorPlan","structuredEditorEdits","projectFilesVersion","projectMain","context","editingAllowed","_localGrant"})
            params.remove(key);
        if(snapshot.contains("scope")){
            QJsonObject context{{"file",snapshot.value("file")},{"scope",snapshot.value("scope")},{"text",snapshot.value("text")}};
            if(snapshot.value("selectionFallback").toBool()){
                context.insert("selectionFallback",true);
                selectionFallback=false;
            }
            if(snapshot.value("scope").toString()=="selection"){
                context.insert("range",snapshot.value("range"));
                const auto body=snapshot.value("document").toString();
                if(body.size()<=500000)context.insert("document",body);
                // Keep the optional full context within the private bridge's input budget.
                if(!context.contains("document") || QJsonDocument(context).toJson(QJsonDocument::Compact).size()>3*1024*1024)
                    context.insert("document",QString());
                if(!context.value("document").toString().isEmpty()){
                    context.insert("editDocument",true);
                    liveContext.insert("editDocument",true);
                }
            }
            params.insert("context",context);
            if(!text.trimmed().isEmpty() && isTex(snapshot.value("file").toString()) && !snapshot.value("text").toString().isEmpty()){
                editorEditToken=QUuid::createUuid().toString(QUuid::WithoutBraces);
                params.insert("editorEditToken",editorEditToken);
                params.insert("bindEditorPlan",true);
                params.insert("structuredEditorEdits",true);
                params.insert("projectFilesVersion",1);
                params.insert("projectMain",snapshot.value("projectMain"));
                liveContext.insert("projectClient",params.value("clientMessageId"));
                editOrigin.begin(threadId,params.value("clientMessageId").toString(),documentKey,liveContext);
                editOrigin.cancelledByUser=EditOrigin::cancelsEdit(text);
            }
        }
        params.insert("quietCompletion",true);
        activeClientId=params.value("clientMessageId").toString();
        if(!reserved && (backgroundTurns.size()>=maxParallelTasks || !waitingTurns.isEmpty())){
            reserveWaitingTask(params);return;
        }
        updateControls();
        sendPrepared(params,fromQueue,queuedEntry);
    }
    void sendPrepared(const QJsonObject &params,bool fromQueue,const QJsonValue &queuedEntry){
        const auto clientId=params.value("clientMessageId").toString();
        const auto originalThread=params.value("threadId").toString();
        backend->call("send",params,[this,fromQueue,queuedEntry,clientId,originalThread](const QJsonObject &result,const QString &error){
            if(originalThread.isEmpty() && error.isEmpty() && !clientId.isEmpty() &&
               result.value("clientMessageId")==clientId && !result.value("turnId").toString().isEmpty())
                bindParkedThread(clientId,result.value("threadId").toString(),result.value("title").toString());
            auto it=backgroundTurns.find(originalThread);
            if(it==backgroundTurns.end() || it->awaiting!=clientId)
                it=std::find_if(backgroundTurns.begin(),backgroundTurns.end(),[&](const BackgroundTurn &state){
                    return state.awaiting==clientId && !clientId.isEmpty();
                });
            if(it!=backgroundTurns.end() && it->awaiting==clientId){
                const auto turn=result.value("turnId").toString();
                const auto slot=startingSlots.key(clientId);
                startingSlots.remove(slot);
                const bool confirmed=error.isEmpty() && !turn.isEmpty() && !it->thread.isEmpty() && result.value("threadId")==it->thread &&
                    result.value("clientMessageId").toString(clientId)==clientId &&
                    (it->turn.isEmpty() || it->turn==turn);
                if(confirmed)it->turn=turn;
                if(confirmed)it->origin.setProjectPolicy(result.value("projectPolicy").toObject());
                if(confirmed && !it->token.isEmpty() && !it->origin.confirm(it->thread,turn,clientId))it->token.clear();
                it->awaiting.clear();
                if(result.value("desktopQueue").toBool())it->desktop=true;
                if(!confirmed && (it->thread.isEmpty() || (result.value("delivery")=="rejected" && it->turn.isEmpty()))){
                    markOutgoing(slot,clientId,result.value("delivery")=="rejected"?"rejected":"uncertain");
                    if(slot==draftKey())setStatus(error.isEmpty()?QString("发送未确认，请先核对原对话。"):error,true);
                }else recordBackgroundDelivery(it.value(),clientId,confirmed);
                if(!confirmed || result.value("finished").toBool() || !it->terminal.isEmpty()){
                    const auto done=it.value();
                    backgroundTurns.erase(it);
                    const auto terminal=done.terminal.isEmpty()?QString("completed"):done.terminal;
                    completeBackground(done,confirmed?terminal:QString("failed"));
                    if(confirmed && documentKey==done.document && threadId==done.thread && !loadingHistory && !busy && ready)readHistory();
                }else{
                    const auto owner=it->thread;
                    const auto paper=it->document;
                    if(it->cancelled)interruptTurn(owner,turn);
                    if(threadId==owner && documentKey==paper && !busy && !loadingHistory)readHistory();
                }
                stopIfHidden();
                updateControls();
                return;
            }
            if(outgoing.value("clientMessageId").toString()!=clientId)return;
            if(!error.isEmpty()){
                const bool rejected=result.value("delivery")=="rejected" && outgoing.value("turnId").toString().isEmpty();
                if(!rejected && !editorEditToken.isEmpty() && !clientId.isEmpty() && !threadId.isEmpty())
                    unconfirmedEdits.insert(clientId,currentTurn());
                if(fromQueue && rejected){
                    removePendingMessage();
                    outgoing={};
                    preferences->remove("outgoing/"+draftKey());
                    followUps.prepend(queuedEntry);
                    saveFollowUps();
                }else failOutgoing(rejected);
                busy=false;cancelRequested=false;replyPhase=ReplyPhase::Idle;
                editorEditToken.clear();editCompletedTurn.clear();
                if(fromQueue)queuePaused=true;
                saveDraft();preferences->sync();
                setStatus(rejected?error:"未确认送达。请核对原对话后再处理。",true);
                updateControls();
                scheduleDeliveryCheck();
                stopIfHidden();
                return;
            }
            const auto acknowledged=result.value("threadId").toString();
            const auto turn=result.value("turnId").toString();
            const auto observed=outgoing.value("turnId").toString();
            if(acknowledged.isEmpty() || (!threadId.isEmpty() && acknowledged!=threadId) ||
               (!observed.isEmpty() && observed!=turn) || turn.isEmpty() ||
               result.value("clientMessageId").toString(clientId)!=clientId ||
               (!editorEditToken.isEmpty() && !editOrigin.confirm(acknowledged,turn,clientId))){
                editorEditToken.clear();editCompletedTurn.clear();busy=false;
                activeTurnId.clear();replyPhase=ReplyPhase::Idle;
                failOutgoing(false);
                setStatus("收到的回执与发送记录不一致。请先核对原对话。",true);
                updateControls();scheduleDeliveryCheck();return;
            }
            editOrigin.setProjectPolicy(result.value("projectPolicy").toObject());
            bindSendThread(acknowledged);
            if(result.value("desktopQueue").toBool())desktopQueueTurn=true;
            if(desktopQueueTurn || result.value("desktopRelay").toBool()){
                modelSettingsTurn.clear();
                updateThreadSettings({},true);
            }else{
                if(desktopSettingsThread==threadId)desktopSettingsThread.clear();
                modelSettingsTurn=turn;
            }
            acceptPendingMessage(turn);
            saveDraft();
            if(busy){
                if(result.value("finished").toBool()){
                    busy=false;cancelRequested=false;replyPhase=ReplyPhase::Idle;
                }else{
                    activeTurnId=turn;replyPhase=ReplyPhase::Generating;
                    if(cancelRequested)requestInterrupt();
                }
            }
            if(!turn.isEmpty() && editCompletedTurn==turn)applyEditorResponse(turn);
            else if(!busy){editorEditToken.clear();editCompletedTurn.clear();}
            if(!busy)catchUpAfterTurn();
            stopIfHidden();
            refreshEditorWatch();
            updateControls();scheduleQueuedSend();
        });
    }
    void interrupt(){
        if((!busy && (!otherTurnRunning || controlledTurn().isEmpty())) || cancelRequested || replyPhase==ReplyPhase::Applying)return;
        cancelRequested=true;
        editorEditToken.clear();editCompletedTurn.clear();
        setStatus({});
        updateControls();
        if(generatingReply())requestInterrupt();
    }
    void requestInterrupt(){
        interruptTurn(threadId,controlledTurn());
    }
    void interruptTurn(const QString &id,const QString &turn){
        if(id.isEmpty() || turn.isEmpty())return;
        backend->call("interrupt",{{"threadId",id},{"turnId",turn}},[this,id,turn](const QJsonObject &result,const QString &error){
            auto background=backgroundTurns.find(id);
            if(background!=backgroundTurns.end() && background->turn==turn &&
               (!error.isEmpty() || !result.value("interrupted").toBool()))background->cancelled=false;
            if(threadId!=id || controlledTurn()!=turn)return;
            if(!error.isEmpty() || !result.value("interrupted").toBool()){
                cancelRequested=false;
                setStatus(error.isEmpty()?"Codex 尚未确认停止。":error,!error.isEmpty());
                updateControls();
            }
        });
    }
    static void observeEditorReply(EditOrigin &origin,const QJsonObject &event){
        const auto kind=event.value("event").toString();
        if(kind!="message" && kind!="delta" && kind!="answerStarted")return;
        origin.observe(event.value("threadId").toString(),event.value("turnId").toString(),
                       event.value("itemId").toString(),event.value("phase").toString(),
                       event.value("text").toString(),kind=="message" && event.value("final").toBool(true));
    }
    void handleEvent(const QJsonObject &event){
        const QString kind=event.value("event").toString(),id=event.value("threadId").toString();
        if(handleQuestionEvent(kind,id,event))return;
        if(kind=="modelCatalogInvalidated"){
            invalidateModelCatalog();
            diagnostic();
            return;
        }
        if(kind=="threadCreated"){
            const auto client=event.value("clientMessageId").toString();
            if(!client.isEmpty() && backgroundTurns.contains(pendingKey(client))){
                bindParkedThread(client,id,event.value("title").toString());
                return;
            }
            if(!busy || !pendingUser || !threadId.isEmpty() || id.isEmpty() ||
               client.isEmpty() || client!=activeClientId)return;
            title=event.value("title").toString();
            bindSendThread(id);
            if(!editorEditToken.isEmpty())editOrigin.thread=id;
            displayedThread=id;
            updateThreadSettings(event,true);
            saveConversation();populatePicker();diagnostic();return;
        }
        if(kind=="modelSettings" && id==threadId){
            updateThreadSettings(event);
            diagnostic();return;
        }
        const auto turn=event.value("turnId").toString();
        if(kind=="contextUsage"){
            if(id==threadId && !turn.isEmpty() && (turn==activeTurnId ||
               (pendingUser && turn==outgoing.value("turnId").toString()))){
                setContextUsage(turn,event.value("usage").toObject());
                diagnostic();
            }
            return;
        }
        if(kind=="desktopQueueSettings"){
            if(id==threadId && pendingUser && !outgoing.isEmpty() &&
               outgoing.value("clientMessageId")==event.value("clientMessageId")){
                desktopSettingsThread=id;
                updateModelButton();
            }
            return;
        }
        if(kind=="desktopQueued"){
            if(id==threadId && pendingUser && !outgoing.isEmpty() &&
               outgoing.value("clientMessageId")==event.value("clientMessageId")){
                desktopQueueTurn=true;
                pendingUser->setDeliveryStatus("已送达，等待开始");
                displayedThread=id;
                refreshEditorWatch();
                updateControls();
            }
            return;
        }
        if(kind=="turnObserved"){
            auto parked=backgroundTurns.find(id);
            if(parked!=backgroundTurns.end() && !parked->awaiting.isEmpty() && !turn.isEmpty()){
                if(!parked->turn.isEmpty() && parked->turn!=turn)return;
                parked->turn=turn;
                parked->origin.turn=turn;
                return;
            }
            if(id==threadId && pendingUser && !outgoing.isEmpty() && !outgoing.contains("expectedTurn") && !turn.isEmpty()){
                if(!editOrigin.turn.isEmpty() && editOrigin.turn!=turn)return;
                editOrigin.turn=turn;
                outgoing.insert("turnId",turn);
                persistOutgoing();
            }
            return;
        }
        auto parked=backgroundTurns.find(id);
        if(parked!=backgroundTurns.end() && parked->turn==turn){
            if(!parked->terminal.isEmpty())return;
            if(!parked->token.isEmpty())observeEditorReply(parked->origin,event);
            if(kind=="delta"){
                if(event.value("phase")!="commentary")
                    parked->partials[messageKey(event.value("itemId").toString(),turn)]+=event.value("delta").toString();
            }else if(kind=="message"){
                parked->partials.remove(messageKey(event.value("itemId").toString(),turn));
            }else if(kind=="completed"){
                if(!parked->awaiting.isEmpty() && !event.value("recoveryNeeded").toBool()){
                    // A fast desktop reply can finish before the send acknowledgment.
                    // Keep the original client ID and wait for that exact receipt.
                    parked->terminal=event.value("status").toString("failed");
                    return;
                }
                const auto state=parked.value();
                backgroundTurns.erase(parked);
                if(!state.awaiting.isEmpty())startingSlots.remove(startingSlots.key(state.awaiting));
                if(event.value("recoveryNeeded").toBool())
                    recordBackgroundDelivery(state,event.value("clientMessageId").toString(),false);
                else if(!state.awaiting.isEmpty())recordBackgroundDelivery(state,state.awaiting,true);
                completeBackground(state,event.value("recoveryNeeded").toBool()?QString("failed"):event.value("status").toString());
                if(id==threadId && ready && !loadingHistory)readHistory();
                stopIfHidden();
                updateControls();
                scheduleQueuedSend();
            }
            return;
        }
        if(id!=threadId || replyPhase==ReplyPhase::Applying || (!busy && !pendingUser) ||
           (!activeTurnId.isEmpty() && turn!=activeTurnId) ||
           (!editOrigin.turn.isEmpty() && !editorEditToken.isEmpty() && editOrigin.turn!=turn))return;
        if(!editorEditToken.isEmpty())observeEditorReply(editOrigin,event);
        if(awaitingSteerOrigin)observeEditorReply(*awaitingSteerOrigin,event);
        if(kind=="delta" || kind=="message"){
            if(busy && replyPhase==ReplyPhase::Sending){replyPhase=ReplyPhase::Generating;updateRunStatus();}
            const auto item=messageKey(event.value("itemId").toString(),turn);
            const auto phase=event.value("phase").toString();
            if(phase=="commentary"){
                mergeActivity(turn,item,event.value("text").toString());
                scrollBottom();diagnostic();return;
            }
            auto *message=messageItems.value(item,nullptr);
            if(!message){
                const auto legacyContext=editorEditToken.isEmpty()?liveContext:QJsonObject{};
                message=addMessage("assistant","",item,legacyContext);
                message->turnId=turn;
                message->awaitingHistoryId=true;
            }
            if(kind=="message")message->phase=phase;
            const QString content=kind=="delta"?message->text+event.value("delta").toString():event.value("text").toString();
            message->updateText(content,kind=="message");
        }else if(kind=="completed"){
            const QString state=event.value("status").toString();
            tabResults.insert(editKey(),state=="completed"?"done":state=="interrupted"?"idle":"failed");
            const bool recover=event.value("recoveryNeeded").toBool() && !event.value("clientMessageId").toString().isEmpty();
            if(recover)recordBackgroundDelivery(currentTurn(),event.value("clientMessageId").toString(),false);
            if(state!="completed" && (!followUps.isEmpty() || followUpPending))queuePaused=true;
            if(auto *activity=turnActivities.value(turn,nullptr))activity->setDuration(event.value("durationMs"));
            if(!editorEditToken.isEmpty() && state=="completed" && !cancelRequested && !turn.isEmpty() && !quitting)
                editCompletedTurn=turn;
            else{editorEditToken.clear();editCompletedTurn.clear();}
            busy=false;cancelRequested=false;activeTurnId.clear();
            replyPhase=state=="interrupted"?ReplyPhase::Stopped:ReplyPhase::Idle;
            if(state=="completed" || state=="interrupted"){
                if(feedbackStatusTurn==turn)setStatus(feedbackReadyStatus());
                else if(lastError.isEmpty())setStatus({});
            }
            else setStatus(event.value("error").toObject().value("message").toString("本次回复未完成，可以重试。"),true);
            if(editCompletedTurn==turn && !pendingUser)applyEditorResponse(turn);
            if(recover)scheduleDeliveryCheck();
            if(!busy && !pendingUser)catchUpAfterTurn();
            updateControls();scheduleQueuedSend();
            stopIfHidden();
        }
        diagnostic();
    }
    static QString diskTex(const QString &file){
        QFile source(file);
        if(!source.open(QIODevice::ReadOnly) || source.size()>8*1024*1024)return {};
        const auto bytes=source.readAll();
        if(source.error()!=QFileDevice::NoError)return {};
        const auto encoding=QStringConverter::encodingForData(bytes).value_or(QStringConverter::Utf8);
        QStringDecoder decoder(encoding);
        QString content=decoder.decode(bytes);
        if(decoder.hasError())return {};
        return content.isEmpty()?QStringLiteral(""):content.replace("\r\n","\n");
    }
    enum class EditSave { Pending, Saved, Failed };
    QString editResultKey(const MessageWidget *message)const{
        return receiptKey(threadId,message->turnId,message->text);
    }
    void storeEditResult(MessageWidget *message,const QJsonObject &result){
        const auto key=editResultKey(message);
        visibleReceipts.insert(key,message);
        persistEditReceipt(key,result);
        showReceipt(message,key,result);
    }
    void cacheEditReceipt(const QString &key,const QByteArray &bytes,const QJsonObject &receipt)const{
        receiptCache.remove(key);
        if(bytes.isEmpty() || bytes.size()>16*1024 || receipt.isEmpty())return;
        // Weight for JSON overhead, with a floor limiting the cache to 128 entries.
        const auto cost=qMax<qsizetype>(8192,512+5*bytes.size());
        receiptCache.insert(key,new CachedReceipt{bytes,receipt},cost);
    }
    QJsonObject readEditReceipt(const QString &key)const{
        if(key.isEmpty())return {};
        const auto bytes=preferences->value(key).toByteArray();
        if(bytes.isEmpty()){receiptCache.remove(key);return {};}
        if(auto *hit=receiptCache.object(key);hit && hit->bytes==bytes)return hit->receipt;
        const auto receipt=QJsonDocument::fromJson(bytes).object();
        cacheEditReceipt(key,bytes,receipt);
        return receipt;
    }
    void persistEditReceipt(const QString &key,const QJsonObject &result){
        const auto bytes=QJsonDocument(result).toJson(QJsonDocument::Compact);
        preferences->setValue(key,bytes);
        preferences->sync();
        cacheEditReceipt(key,bytes,result);
    }
    QJsonObject receiptForMessage(const MessageWidget *message)const{
        if(!message || message->editResult.isEmpty())return {};
        const auto key=message->editResult.value("_receiptKey").toString();
        if(key.isEmpty() || key!=editResultKey(message))return {};
        return readEditReceipt(key);
    }
    void showReceipt(MessageWidget *message,const QString &key,const QJsonObject &receipt){
        if(!message || receipt.isEmpty())return;
        // Retry captures the latest buffer. Only an actionable preview needs
        // its original snapshot; a terminal receipt must not pin a manuscript.
        if(message->reviewEdits.isEmpty() && message->reviewSuggestion.isNull() && message->code.isNull()){
            message->snapshot={{"file",receipt.value("file")}};
            message->retryRequest=receipt.value("request").toObject();
        }else if(receipt.contains("request")){
            message->retryRequest=receipt.value("request").toObject();
        }
        message->setEditOutcome(receipt);
        // The message needs the original request hash to reject earlier plans.
        // Diff, locate, build-log and undo actions reload the exact bound receipt.
        message->editResult={{"_receiptKey",key},{"state",receipt.value("state")},
                             {"requestHash",receipt.value("requestHash")}};
    }
    void updateEditReceipt(const QString &key,const QJsonObject &result){
        persistEditReceipt(key,result);
        // A tab can become visible between completion and its queued write.
        if(auto message=visibleReceipts.value(key);message && editResultKey(message)==key)
            showReceipt(message,key,result);
    }
    void trackEditSave(const QString &key,const QJsonObject &receipt,bool checkCurrent=false){
        if(receipt.value("state")!="pending" || receipt.value("savedHash").toString().isEmpty())return;
        const auto file=receipt.value("file").toString();
        auto &receipts=pendingEditSaves[file];
        if(receipts.contains(key))return;
        receipts.insert(key);
        if(!editSaveWatcher.files().contains(file) && QFileInfo::exists(file))editSaveWatcher.addPath(file);
        if(checkCurrent)QTimer::singleShot(0,this,[this,file]{checkSavedReceipts(file);});
    }
    void watchMixedSource(const QString &file){
        if(file.isEmpty() || quitting)return;
        const bool tracked=!mixedProjectKeys.value(file).isEmpty() || pendingEditSaves.contains(file);
        if(tracked && !editSaveWatcher.files().contains(file) && QFileInfo::exists(file))
            editSaveWatcher.addPath(file);
        else if(!tracked && editSaveWatcher.files().contains(file))editSaveWatcher.removePath(file);
    }
    Q_SLOT void editorSaved(const QString &file){
        QTimer::singleShot(0,this,[this,file]{
            checkSavedReceipts(file,true);
            refreshSavedProjectEdits(file);
            watchMixedSource(file);
        });
    }
    void recordEditFailure(MessageWidget *message,const QString &detail,int line=0,const QString &verifiedSource={}){
        if(!message)return;
        tabResults.insert(editKey(),"failed");
        refreshTabs();
        QJsonObject result{{"state","failed"},{"detail",detail},{"failed",true},{"request",message->retryRequest},
                           {"file",message->snapshot.value("file")}};
        if(line>0)result.insert("line",line);
        if(!verifiedSource.isEmpty()){
            result.insert("verifiedSource",verifiedSource);
            result.insert("wholeDocument",message->snapshot.value("editDocument").toBool());
            const auto targets=EditorPlan::retryTargets(texstudioEdit(message->text),message->snapshot);
            if(!targets.isEmpty())result.insert("verifiedTargets",targets);
        }
        storeEditResult(message,result);
        lastEditDetail=detail;lastEditFailed=true;
        diagnostic();
    }
    static QString editorHash(const QString &text){
        return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(),QCryptographicHash::Sha256).toHex());
    }
    // Use the same unique, contextual anchors as selective undo. Never infer
    // a save from a changed digit or a free-floating fragment elsewhere.
    static bool retainsSourceEdit(const QJsonObject &receipt,const QString &text){
        if(text.isNull() || receipt.value("onlyFiles").toBool())return false;
        const auto expected=receipt.value("afterHash").toString(receipt.value("savedHash").toString());
        if(!expected.isEmpty() && editorHash(text)==expected)return true;
        return !receipt.value("undo").toString().isEmpty() &&
               EditReceipt::undoRequest(receipt,text,false,true).value("verified").toBool();
    }
    static bool projectBodyIsUndone(const QJsonObject &receipt,const QString &body){
        if(body.isNull() || receipt.value("onlyFiles").toBool())return false;
        if(receipt.value("projectBeforeHash")==editorHash(body))return true;
        const auto before=receipt.value("projectBeforeAnchors").toString();
        if(before.isEmpty() || retainsSourceEdit(receipt,body))return false;
        return EditReceipt::undoRequest({{"undo",before}},body,false,true).value("verified").toBool();
    }
    void checkSavedReceipts(const QString &file,bool editorConfirmed=false){
        if(quitting || !pendingEditSaves.contains(file))return;
        const auto pending=pendingEditSaves.take(file);
        const auto persisted=diskTex(file);
        const auto hash=persisted.isNull()?QString():editorHash(persisted);
        QSet<QString> waiting;
        for(const auto &key:pending){
            auto result=readEditReceipt(key);
            const auto expected=result.value("savedHash").toString();
            if(result.value("state")!="pending" || result.value("file").toString()!=file || expected.isEmpty())continue;
            const auto check=result.value("saveCheck").toObject();
            const bool newSave=editorConfirmed || (!check.isEmpty() && check.value("disk")!=hash);
            if(persisted.isNull() || (hash!=expected && !newSave)){
                waiting.insert(key);
                continue;
            }
            const bool retained=hash!=expected && hash!=check.value("before").toString() &&
                retainsSourceEdit(result,persisted);
            if(hash==expected || retained){
                result.insert("state","saved");
                result.remove("detail");
                result.remove("savedHash");
                result.remove("saveCheck");
                if(result.value("build").toObject().value("state")=="waiting_save"){
                    queueEditBuild(key,result);
                }else updateEditReceipt(key,result);
            }else if(!check.isEmpty() && (editorConfirmed || !persisted.isEmpty())){
                const bool reverted=hash==check.value("before").toString();
                if(!result.value("projectReceipt").toObject().value("id").toString().isEmpty()){
                    if(reverted || projectBodyIsUndone(result,persisted))result=projectBodyReverted(result);
                    else{
                        result.insert("state","recovery");
                        result.insert("detail","文稿已变更，项目文件仍保留。请核对正文和文件引用。");
                        for(const auto field:{"build","savedHash","saveCheck"})result.remove(field);
                    }
                    updateEditReceipt(key,result);
                    continue;
                }
                result.insert("state",reverted?"reverted":"changed");
                result.insert("detail",reverted?"本轮修改已在保存前撤销。":"已保存文稿，无法核对本轮全部改动，未触发自动编译。");
                result.remove("build");
                result.remove("saveCheck");
                result.remove("savedHash");
                updateEditReceipt(key,result);
            }else waiting.insert(key);
        }
        if(!waiting.isEmpty()){
            pendingEditSaves.insert(file,waiting);
            if(!editSaveWatcher.files().contains(file) && QFileInfo::exists(file))editSaveWatcher.addPath(file);
        }else watchMixedSource(file);
        diagnostic();
    }
    static bool skipsAutoCompile(const QString &request){
        static const QRegularExpression optOut(
            R"((?:先别|先不|暂不|暂缓|不要|别|不|不用|无需|不必|不需要|跳过)\s*(?:自动\s*|再\s*)?(?:编译|重编|构建\s*PDF)|\b(?:do not|don't|without|skip)\s+(?:automatically\s+)?(?:compil(?:e|ing)|recompil(?:e|ing)|typeset(?:ting)?)\b)",
            QRegularExpression::CaseInsensitiveOption);
        return optOut.match(request).hasMatch();
    }
    static QString assetPath(const QJsonObject &receipt,const QString &relative){
        const auto root=QFileInfo(receipt.value("projectMain").toString()).absoluteDir();
        if(relative.isEmpty() || relative.contains(':') || !QDir::isRelativePath(relative) ||
           QDir::fromNativeSeparators(relative).split('/').contains(".."))return {};
        const auto path=root.absoluteFilePath(relative);
        const auto canonical=QFileInfo(path).canonicalFilePath();
        return !canonical.isEmpty() && canonical.compare(QDir::cleanPath(path),Qt::CaseInsensitive)==0?canonical:QString();
    }
    static bool retainsProjectAssets(const QJsonObject &receipt){
        for(const auto &row:receipt.value("projectReceipt").toObject().value("files").toArray()){
            const auto item=row.toObject();
            const auto path=assetPath(receipt,item.value("path").toString());
            QFile file(path);
            QCryptographicHash digest(QCryptographicHash::Sha256);
            if(path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size()>32*1024*1024 ||
               !digest.addData(&file) || QString::fromLatin1(digest.result().toHex())!=item.value("after").toString())return false;
        }
        return true;
    }
    void queueEditBuild(const QString &key,QJsonObject receipt,bool manual=false){
        if(quitting || editorBuild->contains(key))return;
        auto build=receipt.value("build").toObject();
        build.remove("detail");
        build.remove("errorFile");
        build.remove("line");
        build.remove("log");
        build.remove("pdf");
        build.remove("previewRefreshRequested");
        for(const auto k:{"latestOnly","sourceHash","inputHash","buildId"})build.remove(k);
        build.insert("manualRetry",manual);
        QJsonArray inputs;
        for(const auto &entry:receipt.value("projectFiles").toArray()){
            const auto path=assetPath(receipt,entry.toString());
            if(!path.isEmpty())inputs.append(path);
        }
        build.insert("inputFiles",inputs);
        build.insert("state","queued");
        receipt.insert("build",build);
        updateEditReceipt(key,receipt);
        editorBuild->enqueue(key,receipt.value("file").toString(),build);
    }
    void updateBuildReceipts(const QStringList &keys,const QJsonObject &changes){
        if(quitting)return;
        for(const auto &key:keys){
            auto receipt=readEditReceipt(key);
            if(receipt.isEmpty() || receipt.value("state")!="saved")continue;
            auto build=receipt.value("build").toObject();
            if(changes.value("state")=="running" || changes.value("state")=="queued" ||
               changes.value("state")=="superseded"){
                for(const auto k:{"pdf","errorFile","log","line","detail","previewRefreshRequested","latestOnly"})build.remove(k);
            }
            for(auto entry=changes.constBegin();entry!=changes.constEnd();++entry)build.insert(entry.key(),entry.value());
            receipt.insert("build",build);
            updateEditReceipt(key,receipt);
        }
        diagnostic();
    }
    void retryBuild(const QString &key){
        const auto receipt=readEditReceipt(key);
        const auto build=receipt.value("build").toObject();
        const auto state=build.value("state").toString();
        if(receipt.value("state")!="saved" || (state!="failed" && state!="unverified" && state!="superseded") || editorBuild->contains(key))return;
        requestHost("buildContext",{},[this,key,receipt,build](const QJsonObject &value){
            auto updated=receipt;
            if(build.value("root").toString().isEmpty() && currentFile()==receipt.value("file").toString())
                updated.insert("build",value.value("build").toObject());
            queueEditBuild(key,updated,true);
        });
    }
    void showBuildLog(const QString &path){
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly)){
            QMessageBox::information(dock,"TeXstudio 编译日志","找不到本轮编译日志，可重新编译。");
            return;
        }
        constexpr qint64 limit=512*1024;
        const auto bytes=file.read(limit);
        auto log=QString::fromUtf8(bytes);
        if(log.contains(QChar::ReplacementCharacter))log=QString::fromLocal8Bit(bytes);
        if(!file.atEnd())log+=QStringLiteral("\n\n（日志仅显示前 512 KiB）");
        auto *dialog=new QDialog(window);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle("编译日志 · "+QFileInfo(path).fileName());
        auto *layout=new QVBoxLayout(dialog);
        auto *viewer=new QPlainTextEdit(dialog);
        viewer->setReadOnly(true);
        viewer->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        viewer->setPlainText(log);
        layout->addWidget(viewer);
        dialog->resize(680,460);
        dialog->show();
    }
    // A sibling may have saved the paper since capture and the author may have
    // edited it again in memory. Only trust an unbroken series of verified saves.
    struct SaveStep { qint64 serial; QString from,to; };
    qint64 saveSerial=0;
    QHash<QString,QList<SaveStep>> saveTrails;
    bool savedBySibling(const QJsonObject &snapshot,const QString &before,const QString &disk)const{
        const auto start=snapshot.value("_saveSerial").toInteger(-1);
        if(start<0 || disk.isEmpty() || snapshot.value("projectClient").toString().isEmpty())return false;
        const auto trail=saveTrails.constFind(fileKey(snapshot.value("file").toString()));
        if(trail==saveTrails.cend() || trail->isEmpty() || trail->last().to!=editorHash(disk))return false;
        const auto base=editorHash(before);
        for(const auto &step:*trail)if(step.serial>start && step.from==base)return true;
        return false;
    }
    EditSave saveCleanDirectEdit(const QJsonObject &snapshot,const QJsonObject &applied){
        const auto file=snapshot.value("file").toString();
        const auto before=snapshot.value("scope").toString()=="document"?snapshot.value("text").toString():
            snapshot.value("document").toString();
        const auto latest=applied.value("documentBefore").toString();
        const auto after=applied.value("documentAfter").toString();
        const auto disk=diskTex(file);
        if(before.isEmpty() || !isTex(file) || file!=currentFile() ||
           (disk!=before && disk!=latest && !savedBySibling(snapshot,before,disk)))return EditSave::Pending;
        if(latest.isEmpty() || after.isEmpty())return EditSave::Failed;
        // TeXstudio's silent save skips the optional check-in triggered by File > Save.
        if(!QMetaObject::invokeMethod(window,"fileSave",Qt::DirectConnection,Q_ARG(bool,true)))return EditSave::Failed;
        const auto persisted=diskTex(file);
        if(persisted.isNull() || persisted!=after)return EditSave::Failed;
        const auto key=fileKey(file),from=editorHash(disk);
        if(saveTrails.size()>=64 && !saveTrails.contains(key))saveTrails.erase(saveTrails.begin());
        auto &trail=saveTrails[key];
        if(!trail.isEmpty() && trail.last().to!=from)trail.clear();
        trail.append(SaveStep{++saveSerial,from,editorHash(after)});
        if(trail.size()>64)trail.removeFirst();
        return EditSave::Saved;
    }
    void offerDeferredEdit(){
        if(busy || fileKey(currentFile())!=documentKey || !deferredEdits.contains(editKey()))return;
        const auto edit=deferredEdits.value(editKey());
        if(!edit.origin.finalItem.isEmpty() && !messageItems.contains(messageKey(edit.origin.finalItem,edit.turn)))return;
        deferredEdits.remove(editKey());
        deferredOrder.removeAll(editKey());
        liveContext=edit.context;
        editRequest=edit.request;
        activeClientId=edit.clientId;
        editOrigin=edit.origin;
        editorEditToken=edit.token;
        editCompletedTurn=edit.turn;
        applyEditorResponse(edit.turn);
    }
    bool isReplayedPlan(const MessageWidget *current,const QJsonObject &plan)const{
        // A stale legacy tag alone is harmless. The same tag and its old
        // edits, or a verbatim answer to a different request, signal a replay.
        const auto tag=plan.value("token").toString();
        for(const auto *other:std::as_const(messageItems)){
            if(other==current || other->role!="assistant" || !other->final || other->turnId==current->turnId)continue;
            if(tag.isEmpty()){
                if(other->text==current->text && !other->editResult.isEmpty() &&
                   other->editResult.value("requestHash").toString()!=editorHash(editRequest.value("text").toString()))return true;
                continue;
            }
            if(!other->text.contains(tag))continue;
            const auto old=texstudioEdit(other->text);
            if(planSignature(old)==planSignature(plan))return true;
        }
        return matchBufferedPlan(plan,current->text,editorHash(editRequest.value("text").toString()));
    }
    void applyEditorResponse(const QString &turn){
        const auto token=std::exchange(editorEditToken,QString{});
        const auto origin=std::exchange(editOrigin,EditOrigin{});
        const auto completed=std::exchange(editCompletedTurn,QString{});
        if(token.isEmpty() || turn.isEmpty() || completed!=turn || origin.finalItem.isEmpty() || quitting)return;
        if(origin.cancelledByUser)return;
        auto *planMessage=messageItems.value(messageKey(origin.finalItem,turn),nullptr);
        if(!planMessage && origin.confirmed && origin.turn==turn && origin.thread==threadId &&
           !origin.finalText.isEmpty() && !origin.ambiguous){
            // The final item may have arrived while parked, just before a
            // history read that still lacked it. Only use the live turn event.
            planMessage=addMessage("assistant","",messageKey(origin.finalItem,turn));
            planMessage->turnId=turn;
            planMessage->phase="final_answer";
            planMessage->awaitingHistoryId=true;
            planMessage->updateText(origin.finalText,true);
        }
        if(!planMessage || !planMessage->editResult.isEmpty() || !readEditReceipt(editResultKey(planMessage)).isEmpty())return;
        planMessage->snapshot=liveContext;
        planMessage->retryRequest=editRequest;
        const auto failBinding=[this,planMessage](const QString &why){recordEditFailure(planMessage,why);};
        if(!origin.matches(threadId,turn,activeClientId,documentKey,liveContext,planMessage) ||
           fileKey(liveContext.value("file").toString())!=documentKey || fileKey(currentFile())!=documentKey){
            failBinding("当前回复与发送记录或文稿快照不一致，未应用修改。");return;
        }
        if(origin.ambiguous){
            failBinding("本轮收到多份修改方案，无法确定应应用哪一份。");return;
        }
        const auto plan=texstudioEdit(planMessage->text);
        const auto problem=origin.projectProblem(plan);
        if(!problem.isEmpty()){failBinding(problem);return;}
        const auto action=plan.value("action").toString();
        if(plan.isEmpty() || (action!="apply" && action!="review")){
            failBinding("修改方案格式不完整，请重新生成完整的修改方案。");return;
        }
        const auto returned=plan.value("token").toString();
        if(!returned.isEmpty() && editRequest.value("supersededEditorTokens").toArray().contains(returned)){
            failBinding("这份方案生成于补充指令之前，已停止应用。");return;
        }
        if(returned!=token && isReplayedPlan(planMessage,plan)){
            failBinding("这份方案与历史回复重复，已拦截旧修改。请核对要修改的位置。");return;
        }
        prepareVerifiedEdit(planMessage,plan,liveContext);
    }
    void prepareVerifiedEdit(MessageWidget *planMessage,const QJsonObject &plan,const QJsonObject &sourceContext,
                             const ParkedEdit &parked={}){
        const auto changes=plan.value("edits").toArray();
        const auto noChange=[this,parked,planMessage]{
            if(planMessage && planMessage->reviewEdits.isEmpty() && planMessage->code.isNull()){
                planMessage->snapshot={};planMessage->retryRequest={};
            }
            if(!parked)setStatus("本轮没有可应用的修改。");
        };
        const auto files=plan.value("files").toArray();
        if(changes.isEmpty() && files.isEmpty()){noChange();return;}

        const auto selected=sourceContext.value("scope")=="selection";
        const auto selectedText=selected?sourceContext.value("text").toString():QString();
        const bool useDocument=selected && sourceContext.value("editDocument").toBool();
        auto editContext=sourceContext;
        if(useDocument){
            editContext.insert("scope","document");
            editContext.insert("text",sourceContext.value("document"));
        }
        const auto original=editContext.value("text").toString();
        if(planMessage)planMessage->snapshot=editContext;
        auto fail=[this,planMessage,parked](const QString &error){
            if(parked)backgroundFailure(*parked,error);
            else recordEditFailure(planMessage,error);
        };
        if(plan.contains("files") && (!plan.value("files").isArray() || files.size()>16)){
            fail("本轮的项目文件清单无效，未应用任何修改。");return;
        }
        if(!files.isEmpty()){
            if(plan.value("action")!="apply" || !sourceContext.contains("projectClient")){
                fail("文件方案尚未执行。请在新一轮明确指定要生成或修改的项目文件。");return;
            }
            editContext.insert("projectOutputs",files);
            editContext.insert("projectTurn",parked?parked->turn:planMessage->turnId);
            if(changes.isEmpty()){
                applyCheckedEdit(editContext,{}, {},planMessage,true,{},parked);return;
            }
        }
        const auto selectionOffset=useDocument?selectionOffsetIn(sourceContext,original):qsizetype(0);
        const bool lostSelection=(useDocument && selectionOffset<0) ||
            (!selected && sourceContext.value("selectionFallback").toBool());
        QList<EditorPlan::Patch> edits;
        EditorPlan::Snapshot documentSnapshot(original);
        EditorPlan::Snapshot selectionSnapshot(selectedText,useDocument && !lostSelection?&documentSnapshot:nullptr,selectionOffset);
        for(qsizetype index=0;index<changes.size();++index){
            const auto object=changes.at(index).toObject();
            const auto scope=object.value("scope").toString();
            if((scope=="selection" && !selected && !lostSelection) || (scope=="document" && selected && !useDocument) ||
               (!scope.isEmpty() && scope!="selection" && scope!="document")){
                fail("修改范围与本轮附带的文稿不符。");
                return;
            }
            const bool inSelection=scope=="selection" && !lostSelection;
            const auto &source=inSelection?selectedText:original;
            auto &snapshot=inSelection?selectionSnapshot:documentSnapshot;
            const auto first=edits.size();
            const auto error=object.contains("op")
                ?EditorPlan::structuralPatches(object,source,snapshot,edits)
                :EditorPlan::legacyPatch(object,source,snapshot,edits);
            if(!error.isEmpty()){
                fail(QString("第 %1 项修改未通过核对。").arg(index+1)+error+"方案保留，可基于最新文稿重试。");
                return;
            }
            for(auto i=first;i<edits.size();++i){
                edits[i].item=index+1;
                if(inSelection)edits[i].start+=selectionOffset;
            }
        }
        if(edits.isEmpty()){
            if(!files.isEmpty())applyCheckedEdit(editContext,{}, {},planMessage,true,{},parked);
            else noChange();
            return;
        }
        std::sort(edits.begin(),edits.end(),[](const auto &a,const auto &b){return a.start>b.start;});
        const auto &last=edits.first();
        const auto start=edits.last().start,end=last.start+last.length;
        const auto previous=original.mid(start,end-start);
        auto replacement=previous;
        auto boundary=end;
        for(const auto &edit:edits){
            if(edit.start+edit.length>boundary){fail("修改范围重叠，整轮尚未应用。");return;}
            replacement.replace(edit.start-start,edit.length,edit.replacement);
            boundary=edit.start;
        }
        replacement.replace("\r\n","\n");
        if(replacement==previous){noChange();return;}

        QJsonArray patches;
        for(const auto &edit:edits)patches.append(QJsonObject{{"start",qint64(edit.start)},
            {"end",qint64(edit.start+edit.length)},{"after",edit.replacement},{"label",edit.label},{"item",qint64(edit.item)}});
        if(plan.value("action").toString()=="review"){
            auto revised=original;
            revised.replace(start,end-start,replacement);
            const auto cost=2*(revised.size()+original.size()+editContext.value("document").toString().size())+
                            QJsonDocument(patches).toJson(QJsonDocument::Compact).size()+512;
            pendingPreviews.insert(editResultKey(planMessage),
                new PendingPreview{revised,editContext,planMessage->retryRequest,patches},cost);
            planMessage->setReviewSuggestion(revised,editContext,patches);
            if(dock->isVisible())showReview(revised,editContext,planMessage);
            return;
        }
        applyCheckedEdit(editContext,replacement,patches,planMessage,true,EditOrigin::retryDigest(sourceContext),parked);
    }
    void applyCheckedEdit(const QJsonObject &context,const QString &replacement,const QJsonArray &patches,
                          QPointer<MessageWidget> target,bool autoSave,const QString &verifiedSource={},
                          const ParkedEdit &parked={}){
        const auto id=parked?parked->thread:threadId;
        const auto key=parked?backgroundKey(*parked):target?editResultKey(target):QString();
        const auto requestText=parked?parked->request.value("text").toString():
                                   target?target->retryRequest.value("text").toString():QString();
        if(!parked){busy=true;replyPhase=ReplyPhase::Applying;}
        writingThreads.insert(id);
        updateControls();
        QJsonObject request{{"context",context},{"replacement",replacement}};
        if(!patches.isEmpty())request.insert("edits",patches);
        const bool onlyFiles=context.contains("projectOutputs") && patches.isEmpty();
        if(context.contains("projectOutputs")){
            request.insert("projectThread",id);
            request.insert("projectKey",key);
        }
        const bool autoCompile=autoSave && !onlyFiles && !key.isEmpty() && !skipsAutoCompile(requestText);
        if(autoCompile)request.insert("autoCompile",true);
        writeInOrder(request,[this,context,target,autoSave,autoCompile,verifiedSource,parked,key,id,requestText](const QJsonObject &value){
            writingThreads.remove(id);
            const bool applied=value.value("ok").toBool();
            const auto saved=value.value("onlyFiles").toBool()?EditSave::Saved:
                applied && autoSave?saveCleanDirectEdit(context,value):EditSave::Pending;
            if(!parked){busy=false;replyPhase=ReplyPhase::Idle;}
            if(applied){
                const auto restoredSource=value.value("source").toObject();
                if(attachContext && restoredSource.value("file").toString()==currentFile() &&
                   restoredSource.contains("scope"))refreshSelectionAfterEdit(restoredSource,value);
                if(!parked){
                    lastEditDetail=saved==EditSave::Saved?"已直接修改并保存 .tex。":"已直接修改编辑器，待保存。";
                    if(value.value("onlyFiles").toBool())lastEditDetail="已写入项目文件。";
                    lastEditFailed=false;
                    tabResults.insert(editKey(),"done");
                }
                const auto file=context.value("file").toString();
                const auto before=value.value("documentBefore").toString(),after=value.value("documentAfter").toString();
                QJsonObject result{{"state",saved==EditSave::Saved?"saved":"pending"},{"file",file},
                    {"hunks",EditReceipt::hunks(before,after,value.value("edits").toArray())}};
                if(value.contains("projectFiles")){
                    if(!value.value("onlyFiles").toBool()){
                        result.insert("projectBeforeHash",editorHash(before));
                        result.insert("projectBeforeAnchors",EditReceipt::beforeAnchors(before,after,value.value("edits").toArray()));
                    }
                    result.insert("projectFiles",value.value("projectFiles"));
                    result.insert("projectReceipt",value.value("projectReceipt"));
                    result.insert("projectMain",context.value("projectMain"));
                    result.insert("onlyFiles",value.value("onlyFiles"));
                }
                if(!key.isEmpty())result.insert("requestHash",editorHash(requestText));
                result.insert("undo",EditReceipt::undoData(before,after,value.value("edits").toArray()));
                result.insert("afterHash",editorHash(after));
                if(saved!=EditSave::Saved){
                    result.insert("savedHash",editorHash(after));
                    result.insert("saveCheck",QJsonObject{{"before",editorHash(before)},{"disk",editorHash(diskTex(file))}});
                    if(saved==EditSave::Failed)result.insert("detail","未确认自动保存，请用 Ctrl+S 保存。");
                }
                if(autoCompile){
                    auto build=value.value("build").toObject();
                    const auto hunks=result.value("hunks").toArray();
                    if(!hunks.isEmpty())build.insert("lineForBuild",hunks.first().toObject().value("newTarget").toObject().value("line"));
                    build.insert("state","waiting_save");
                    result.insert("build",build);
                }
                if(!key.isEmpty()){
                    pendingPreviews.remove(key);
                    if(target){
                        target->snapshot={{"file",file}};
                        target->reviewSuggestion={};target->reviewEdits={};
                        storeEditResult(target,result);
                        target->render();
                    }else updateEditReceipt(key,result);
                    if(result.contains("projectBeforeHash"))watchMixedSource(file);
                    if(saved==EditSave::Saved && autoCompile)queueEditBuild(key,result);
                    else trackEditSave(key,result,true);
                }
                if(!autoSave){pages->setCurrentIndex(0);clearShownEdit();}
            }else if(value.contains("recoveryReceipt")){
                const auto recovery=value.value("recoveryReceipt").toObject();
                if(target)storeEditResult(target,recovery);
                else updateEditReceipt(key,recovery);
                tabResults.insert(fileKey(context.value("file").toString())+"/"+id,"failed");
                if(!parked){lastEditDetail=recovery.value("detail").toString();lastEditFailed=true;queuePaused=true;}
            }else{
                const auto reason=value.value("error").toString();
                const auto verified=value.value("conflict").toBool() && !context.contains("projectOutputs")?verifiedSource:QString();
                if(parked)backgroundFailure(*parked,reason,value.value("line").toInt(),verified);
                else{
                    if(!followUps.isEmpty())queuePaused=true;
                    recordEditFailure(target,reason,value.value("line").toInt(),verified);
                }
                if(!autoSave){diffProblem->setText(reason);diffProblem->show();}
            }
            if(!parked){applyButton->setEnabled(true);catchUpAfterTurn();}
            updateControls();
            scheduleQueuedSend();
            stopIfHidden();
        });
    }
    static void showEditProblem(MessageWidget *message,const QString &reason){
        if(!message)return;
        message->ensureReceipt();
        if(!message->editProblem)return;
        message->editProblem->setText(reason);
        message->editProblem->show();
    }
    void undoEdit(MessageWidget *message){
        const auto receipt=receiptForMessage(message);
        if(receipt.isEmpty()){showEditProblem(message,"无法核对当前回执，请重新打开原对话。");return;}
        const auto file=receipt.value("file").toString();
        const auto key=editResultKey(message);
        if(busy || pendingUser || loadingHistory || otherTurnRunning || followUpPending || editorBuild->contains(key)){
            showEditProblem(message,"请等当前操作结束后再撤销。");return;
        }
        if(file.isEmpty() || currentFile()!=file){
            showEditProblem(message,"请先切回本轮修改的文稿。");return;
        }
        if(!receipt.value("projectReceipt").toObject().value("id").toString().isEmpty() ||
           receipt.value("state")=="filesPending" || receipt.value("state")=="recovery"){
            undoProjectEdit(message,receipt,key);return;
        }
        const auto guarded=QPointer<MessageWidget>(message);
        requestHost("capture",{},[this,guarded,receipt,file,key](const QJsonObject &capture){
            if(!guarded || editResultKey(guarded)!=key)return;
            const auto snapshot=capture.value("context").toObject();
            if(!capture.value("ok").toBool() || snapshot.value("file")!=file || !snapshot.contains("document")){
                showEditProblem(guarded,"无法核对当前文稿，已取消撤销。");return;
            }
            const auto body=snapshot.value("document").toString();
            const auto undo=EditReceipt::undoRequest(receipt,body,editorHash(body)==receipt.value("afterHash").toString());
            if(undo.isEmpty()){
                showEditProblem(guarded,"修改位置已变化或无法唯一定位，整轮撤销已取消。");return;
            }
            // The bridge rechecks the complete current buffer before replacing
            // the affected range as a single native editor transaction.
            requestHost("apply",undo,[this,guarded,receipt,key](const QJsonObject &applied){
                if(!applied.value("ok").toBool()){
                    showEditProblem(guarded,applied.value("error").toString("文稿已变化，撤销已取消。"));
                    return;
                }
                auto result=receipt;
                result.insert("state","reverted");
                result.insert("detail","已撤销本轮改稿。可用 Ctrl+S 保存撤销结果。");
                for(const auto field:{"undo","afterHash","build","saveCheck","savedHash"})result.remove(field);
                updateEditReceipt(key,result);
                const auto file=receipt.value("file").toString();
                checkSavedReceipts(file);
                if(attachContext && currentFile()==file)refreshSelectionAfterEdit(applied.value("source").toObject(),applied);
                diagnostic();
            });
        });
    }
    void locateBuildError(MessageWidget *message){
        const auto build=receiptForMessage(message).value("build").toObject();
        const auto file=build.value("errorFile").toString();
        const auto line=build.value("line").toInt();
        if(line<1 || file.isEmpty())return;
        const auto guarded=QPointer<MessageWidget>(message);
        if(fileKey(file)!=fileKey(currentFile()) && isTex(file) && QFileInfo(file).isFile() &&
           window->metaObject()->indexOfMethod("load(QString)")>=0)
            QMetaObject::invokeMethod(window,"load",Qt::DirectConnection,Q_ARG(QString,file));
        if(fileKey(currentFile()).isEmpty() || fileKey(file)!=fileKey(currentFile())){
            showEditProblem(guarded,QString("请打开 %1 并查看第 %2 行。").arg(file).arg(line));return;
        }
        requestHost("capture",{},[this,guarded,file,line](const QJsonObject &value){
            const auto context=value.value("context").toObject();
            const auto body=context.value("document").toString();
            const EditReceipt::Lines lines(body);
            if(body.isEmpty() || line>lines.starts.size() || fileKey(file)!=fileKey(context.value("file").toString())){
                showEditProblem(guarded,"无法核对这条编译错误的位置。");return;
            }
            locateEdit(currentFile(),{{"newTarget",lines.anchor(line-1,0)}},true,guarded);
        });
    }
    void clearShownEdit(){
        reviewCode.clear();reviewContext={};reviewPatches={};reviewingMessage.clear();
        shownHunks={};shownEditFile.clear();diffView->clear();diffProblem->hide();
    }
    void renderShownEdit(){
        const bool dark=window->palette().color(QPalette::Window).lightness()<128;
        diffView->setHtml(EditReceipt::render(shownHunks,shownApplied,dark,expandedDiffHunks));
    }
    void showDiff(const QString &file,const QJsonArray &hunks,bool applied){
        if(applied)clearShownEdit();
        expandedDiffHunks.clear();
        shownEditFile=file;shownHunks=hunks;shownApplied=applied;
        reviewTitle->setText((applied?QString("修改差异"):QString("修改预览"))+"\n"+QFileInfo(file).fileName());
        reviewTitle->setToolTip(file);
        diffProblem->hide();
        diffLocation->clear();
        for(const auto &entry:hunks){
            const auto hunk=entry.toObject();
            const auto target=hunk.value(applied?"newTarget":"oldTarget").toObject();
            const auto label=hunk.value("label").toString(QString("修改处 %1").arg(diffLocation->count()+1));
            diffLocation->addItem(QString("第 %1 行  %2").arg(target.value("line").toInt()).arg(label.isEmpty()?"源码修改":label));
        }
        diffLocation->setVisible(hunks.size()>1);
        renderShownEdit();
        applyButton->setVisible(!applied);
        applyButton->setEnabled(!busy);
        pages->setCurrentIndex(1);
        diagnostic();
    }
    void showReview(const QString &code,const QJsonObject &snapshot,MessageWidget *source){
        reviewCode=code;reviewContext=snapshot;reviewingMessage=source;
        reviewPatches=source?source->reviewEdits:QJsonArray{};
        const int line=snapshot.value("scope")=="selection"?snapshot.value("range").toArray().at(0).toInt():0;
        showDiff(snapshot.value("file").toString(),EditReceipt::hunks(snapshot.value("text").toString(),code,reviewPatches,line),false);
    }
    void locateEdit(const QString &file,const QJsonObject &hunk,bool applied,MessageWidget *message=nullptr){
        auto target=hunk.value(applied?"newTarget":"oldTarget").toObject();
        target.insert("file",file);
        diffProblem->hide();
        requestHost("locateEdit",target,[this,source=QPointer<MessageWidget>(message)](const QJsonObject &value){
            const bool located=value.value("ok").toBool();
            if(!located){
                const auto reason=value.value("error").toString();
                if(source){source->editProblem->setText(reason);source->editProblem->show();}
                else{diffProblem->setText(reason);diffProblem->show();}
            }else if(source)showReceipt(source,editResultKey(source),receiptForMessage(source));
            if(located && sourceEditor)sourceEditor->setFocus(Qt::OtherFocusReason);
            if(testAction){
                testAction->setProperty("editLocatedLine",value.value("line").toInt());
                testAction->setProperty("editLocateError",value.value("error").toString());
            }
            diagnostic();
        });
    }
    void apply(){
        if(busy || shownApplied || reviewContext.isEmpty() || pages->currentIndex()!=1)return;
        applyButton->setEnabled(false);
        applyCheckedEdit(reviewContext,reviewCode,reviewPatches,reviewingMessage,false);
    }
    void hideOldEntries(){
        QStringList names={"Codex：当前窗口对话","Codex：润色选中段落","Codex：检查论证","Codex：解释公式","Codex：恢复原 AI 设置","启动 Codex 论文助手","Codex Sidebar Host"};
        for(const auto &name:config.value("legacyActionNames").toArray())names.append(name.toString());
        for(auto *action:window->findChildren<QAction*>())
            if(action->objectName().startsWith("main/macros/Codex/") && names.contains(action->text()))action->setVisible(false);
        for(auto *menu:window->findChildren<QMenu*>())if(menu->objectName()=="main/macros/Codex"){
            bool visible=false;for(auto *action:menu->actions())if(action->isVisible()&&!action->isSeparator())visible=true;
            if(!visible)menu->menuAction()->setVisible(false);
        }
    }
    void diagnostic(const QColor &composerBorder={}){
        const QString path=config.value("diagnosticFile").toString();if(path.isEmpty() || !dock)return;
        QJsonObject value{{"attached",true},{"registered",channel!=nullptr},{"channel",channel?channel->objectName():QString()},
            {"channelRoundtrip",channel!=nullptr},{"rightDock",window->dockWidgetArea(dock)==Qt::RightDockWidgetArea},
            {"floating",dock->isFloating()},{"visible",dock->isVisible()},{"ready",ready},{"busy",busy},
            {"threadId",threadId},{"activeTex",currentFile()},{"messages",messageItems.size()},{"page",pages?pages->currentIndex():0},
            {"lastError",lastError.isEmpty() && lastEditFailed?lastEditDetail:lastError}};
        if(config.value("testMode").toBool()){
            value.insert("licenseVisible",licenseDialog && licenseDialog->isVisible());
            historySearchDiagnostics(value);
            value.insert("draft",composer?composer->toPlainText():QString());
            int retries=0;for(auto *message:messageItems)if(message->retryEdit && !message->retryEdit->isHidden())++retries;
            value.insert("editRetryCount",retries);
            value.insert("runStatus",runStatus->text());
            value.insert("runStatusVisible",runStatus->isVisible());
            value.insert("attachmentsInline",!selectionRow->isHidden() && selectionRow->y()==documentRow->y());
            value.insert("composerBottomHeight",composerBottom->height());
            value.insert("headerTitle",threadPicker->text());
            value.insert("userQuestion",questionDiagnostic());
            tabDiagnostic(value);
            historyDiagnostic(value);
            value.insert("modelAvailableWidth",modelButton->width());
            value.insert("statusDetail",status->text().isEmpty()?lastEditDetail:status->text());
            value.insert("composerStatusDetail",status->text());
            value.insert("diffText",pages->currentIndex()==1?diffView->toPlainText().left(6000):QString());
            value.insert("diffCanApply",pages->currentIndex()==1 && applyButton->isVisible());
            value.insert("diffHunks",shownHunks.size());
            value.insert("editLocatedLine",QJsonValue::fromVariant(testAction->property("editLocatedLine")));
            value.insert("editLocateError",testAction->property("editLocateError").toString());
            if(auto *message=lastReceipt()){
                const auto receipt=receiptForMessage(message);
                QJsonArray locations;
                for(const auto &entry:receipt.value("hunks").toArray()){
                    const auto hunk=entry.toObject();
                    locations.append(QJsonObject{{"label",hunk.value("label")},
                        {"line",hunk.value("newTarget").toObject().value("line")}});
                }
                value.insert("editReceipt",QJsonObject{{"state",receipt.value("state")},{"locations",locations},
                    {"projectFiles",receipt.value("projectFiles")},
                    {"detail",receipt.value("detail")},{"summary",message->editOutcome->text()},
                    {"canUndo",message->editUndo->isVisible() && message->editUndo->isEnabled()},
                    {"problem",message->editProblem->isHidden()?QString():message->editProblem->text()},
                    {"errorLink",message->buildDetail->text().contains("codex-error-line")},
                    {"diffAction",message->editDiff->text()},{"locateAction",message->editLocate->text()},
                    {"build",receipt.value("build")},{"buildLabel",message->buildStatus->text()},
                    {"buildDetail",message->buildDetail->text()},
                    {"buildRetry",!message->buildRetry->isHidden()},{"buildLog",!message->buildLog->isHidden()}});
            }
#if defined(Q_OS_WIN) && QT_CONFIG(accessibility)
            if(config.contains("shutdownDiagnosticFile")){
                value.insert("accessibilityActive",QAccessible::isActive());
                const auto previews=window->findChildren<QMainWindow*>();
                const auto topLevels=QApplication::topLevelWidgets();
                const auto hasPdf=[](const QWidget *widget){return widget->inherits("PDFDocument");};
                value.insert("pdfPreview",std::any_of(previews.begin(),previews.end(),hasPdf) ||
                             std::any_of(topLevels.begin(),topLevels.end(),hasPdf));
            }
#endif
            value.insert("watchingCursor",watchingCursor);
            if(auto *area=qobject_cast<QAbstractScrollArea*>(currentTeXEditor()))
                value.insert("editorScroll",QJsonArray{area->horizontalScrollBar()->value(),area->verticalScrollBar()->value()});
            const auto attached=attachedSourceState();
            value.insert("sourceScope",attached.value("scope"));
            value.insert("sourceRange",attached.value("range"));
            value.insert("sourceLabel",attachButton->text());
            value.insert("selectionLabel",selectionRow->isHidden()?QString():selectionButton->text());
            value.insert("attachmentEnabled",attachContext);
            value.insert("previewOpen",previewFrame->isVisible());
            value.insert("documentPreviewOpen",previewFrame->isVisible() && previewingDocument);
            value.insert("imagePreviewOpen",window->findChild<QDialog*>("codexImagePreviewDialog")!=nullptr);
            value.insert("selectionPreview",selectionPreview->toPlainText().left(2000));
            value.insert("composerHeight",composer->height());
            value.insert("composerCollapsed",composerCollapsed);
            value.insert("composerVisible",composer->isVisible());
            value.insert("composerManualHeight",composer->manualHeight());
            value.insert("composerCaretProbe",QJsonObject::fromVariantMap(testAction?testAction->property("composerCaretProbe").toMap():QVariantMap()));
            value.insert("composerFocused",window->focusWidget()==composer);
            if(composerBorder.isValid())value.insert("composerBorder",composerBorder.name());
            value.insert("collapseX",collapseButton->x());
            value.insert("sendX",sendButton->x());
            value.insert("sendVisible",sendButton->isVisible());
            value.insert("sendIsStop",sendShowsStop);
            const auto *sendMenu=sendButton->findChild<QMenu*>("codexStopReplyMenu");
            value.insert("sendMenuVisible",sendMenu->isVisible());
            value.insert("copyDesktopFeedbackAvailable",!desktopFeedbackText().trimmed().isEmpty());
            value.insert("copyDesktopFeedbackMenuVisible",sendMenu->isVisible() &&
                sendMenu->findChild<QAction*>("codexCopyDesktopFeedback")->isVisible());
            value.insert("desktopQueueTurn",desktopQueueTurn);
            value.insert("loadingHistory",loadingHistory);
            value.insert("selectedModel",modelId);
            value.insert("selectedEffort",effortId);
            value.insert("selectedSpeed",selectedServiceTier());
            value.insert("effectiveModel",effectiveModel());
            value.insert("effectiveEffort",effectiveEffort());
            value.insert("speedOverride",serviceTier);
            value.insert("modelScope",modelSelectionScope());
            value.insert("desktopSettingsNotice",desktopSettingsThread==threadId && !threadId.isEmpty());
            value.insert("modelLabel",modelButton->text());
            value.insert("contextUsage",QJsonObject{{"usedTokens",contextRing->used()},{"contextWindow",contextRing->capacity()},
                {"percent",contextRing->percent()},{"tooltip",contextRing->toolTip()},
                {"leftOfModel",contextRing->geometry().right()<modelButton->geometry().left()}});
            value.insert("dockWidth",dock->width());
            value.insert("dockMinimumHint",dock->minimumSizeHint().width());
            value.insert("chatContentWidth",messageBody->width());
            value.insert("composerFontSize",composer->document()->defaultFont().pixelSize());
            value.insert("composerPlaceholder",composer->placeholderText());
            value.insert("displayMenuOpen",displayMenu->isVisible());
            value.insert("sidebarVersion",sidebarVersion);
            value.insert("updateStatusLabel",updateStatusAction->text());
            value.insert("installedVersionLabel",installedVersionAction->text());
            value.insert("pendingVersionLabel",pendingVersionAction->text());
            value.insert("updateRetryAvailable",updateRetryAction->isVisible());
            value.insert("testProcessId",QCoreApplication::applicationPid());
            value.insert("testApplicationPath",QCoreApplication::applicationFilePath());
            value.insert("editorEditInFlight",!editorEditToken.isEmpty());
            value.insert("followUpMode",desktopSteers?"steer":"queue");
            value.insert("sendLabel",sendButton->accessibleName());
            value.insert("sendEnabled",sendButton->isEnabled());
            value.insert("draftImages",QJsonArray::fromStringList(draftImages));
            value.insert("deliveryState",outgoing.value("state"));
            value.insert("pendingMessageStatus",pendingUser?pendingUser->deliveryText():QString());
            value.insert("desktopOpenVisible",desktopOpenButton->isVisible());
            value.insert("imagePreviewsVisible",imageRow->isVisible());
            value.insert("queueCount",followUps.size());
            value.insert("queuePaused",queuePaused);
            value.insert("queueMenuOpen",queueMenu->isVisible());
            value.insert("queueHead",followUps.isEmpty()?QString():
                followUps.first().toObject().value("request").toObject().value("text").toString());
            const QRect footerBounds=composeFrame->rect();
            value.insert("footerFits",footerBounds.contains(contextRing->geometry()) && footerBounds.contains(modelButton->geometry()) &&
                                      footerBounds.contains(collapseButton->geometry()) &&
                                      footerBounds.contains(sendButton->geometry()));
            value.insert("modelsLoaded",modelsLoaded);
            value.insert("modelLoadFailed",modelLoadFailed);
            value.insert("modelsLoading",modelsLoading);
            value.insert("modelMenuOpen",modelMenu->isVisible());
            if(modelMenu->isVisible()){
                QJsonArray ids;
                for(const auto &option:models)ids.append(option.toObject().value("id"));
                value.insert("effortOptions",QJsonArray::fromStringList(pickerEfforts()));
                value.insert("speedOptions",QJsonArray::fromStringList(pickerSpeeds()));
                value.insert("modelOptions",ids);
                value.insert("pickerPage",modelMenu->page==ModelPicker::Page::Settings?"settings":
                             modelMenu->page==ModelPicker::Page::Models?"models":"speeds");
                value.insert("pickerSpeedVisible",modelMenu->speed->isVisible());
                value.insert("pickerSliderVisible",modelMenu->slider->isVisible());
                value.insert("pickerListCount",modelMenu->list->isVisible()?modelMenu->list->count():0);
                value.insert("pickerWidth",modelMenu->width());
                const QRect pickerRect(modelMenu->mapToGlobal(QPoint()),modelMenu->size());
                const QRect sidebarRect(dock->mapToGlobal(QPoint()),dock->size());
                const QPoint offset=pickerRect.topLeft()-sidebarRect.topLeft();
                value.insert("pickerBounds",QJsonArray{offset.x(),offset.y(),pickerRect.width(),pickerRect.height()});
                value.insert("pickerFooterY",sendButton->mapToGlobal(QPoint()).y()-sidebarRect.top());
                value.insert("pickerFits",sidebarRect.contains(pickerRect) &&
                             pickerRect.bottom()<sendButton->mapToGlobal(QPoint()).y()+4);
            }
            value.insert("historyMenuOpen",historyDialog && historyDialog->isVisible());
            value.insert("documentKey",documentKey);
            value.insert("newProjectId",newProjectId);
            value.insert("backgroundThread",backgroundTurns.isEmpty()?QString():backgroundTurns.constBegin().key());
            value.insert("backgroundCount",backgroundTurns.size());
            value.insert("historyProjectCount",projectFilter?qMax(0,projectFilter->count()-2):0);
            QJsonArray historyIds;
            if(historyList)for(int i=0;i<historyList->count();++i)historyIds.append(historyList->item(i)->data(Qt::UserRole).toString());
            value.insert("historyIds",historyIds);
            value.insert("historyStatus",historyStatus?historyStatus->text():QString());
            if(auto *menu=newButton->findChild<QMenu*>("codexNewProjectMenu"))value.insert("newProjectMenu",menu->isVisible());
            value.insert("jumpLatestVisible",jumpLatest && jumpLatest->isVisible());
            value.insert("chatScrollValue",scroll->verticalScrollBar()->value());
            value.insert("chatScrollMaximum",scroll->verticalScrollBar()->maximum());
            if(toolbarIconMenu){
                auto *toolbar=qobject_cast<QToolBar*>(toolbarButton->parentWidget());
                value.insert("toolbarTop",toolbar && window->toolBarArea(toolbar)==Qt::TopToolBarArea);
                value.insert("toolbarRightGap",window->width()-toolbarButton->mapTo(window,QPoint(toolbarButton->width(),0)).x());
                bool sharesRow=false;
                for(auto *other:window->findChildren<QToolBar*>(QString(),Qt::FindDirectChildrenOnly)){
                    if(other==toolbar || !other->isVisible() || window->toolBarArea(other)!=Qt::TopToolBarArea)continue;
                    if(toolbar && other->geometry().top()<=toolbar->geometry().center().y() &&
                        other->geometry().bottom()>=toolbar->geometry().center().y())sharesRow=true;
                }
                value.insert("toolbarSharesRow",sharesRow);
                const auto image=toggle->icon().pixmap(QSize(toolbarIconSize,toolbarIconSize)).toImage();
                value.insert("toolbarMenuOpen",toolbarIconMenu->isVisible());
                value.insert("toolbarIconCustom",QFileInfo::exists(toolbarIconPath()));
                value.insert("toolbarIconCornerAlpha",image.pixelColor(0,0).alpha());
                value.insert("toolbarIconCenter",image.pixelColor(image.width()/2,image.height()/2).name());
                const auto *picker=window->findChild<QFileDialog*>("codexToolbarIconPicker");
                value.insert("toolbarPickerOpen",picker && picker->isVisible());
            }
            int copyCount=0;
            int sentImages=0;
            int bubbleCenterOffset=0;
            QString output;
            QJsonArray messageFontSizes;
            for(auto *message:messageItems){
                if(message->role=="assistant")output+=message->displayedText.left(1000)+"\n";
                if(message->role=="user"){
                    sentImages+=message->imageCount;
                    const auto body=message->browser->geometry();
                    bubbleCenterOffset=qMax(bubbleCenterOffset,qAbs(body.top()+body.bottom()+1-message->bubble->height()));
                }
                const auto fontSize=message->textPixelSize();
                if(!messageFontSizes.contains(fontSize))messageFontSizes.append(fontSize);
                if(message->copyReply && !message->copyReply->isHidden())++copyCount;
            }
            value.insert("messageFontSizes",messageFontSizes);
            value.insert("copyReplyCount",copyCount);
            value.insert("activityCount",turnActivities.size());
            value.insert("bubbleCenterOffset",bubbleCenterOffset);
            QString activityText;
            for(auto *details:messageBody->findChildren<QTextBrowser*>("codexActivityText"))
                if(!details->isHidden())activityText+=details->toPlainText()+"\n";
            value.insert("expandedActivityText",activityText.left(4000));
            value.insert("sentImages",sentImages);
            value.insert("assistantText",output.left(6000));
            QJsonArray rich;
            for(auto *message:messageItems)if(message->richReply){
                QJsonObject info{{"id",message->itemId},{"turn",message->turnId},{"phase",message->phase}};
                int headings=0,quotes=0,lists=0,inlineMath=0,inlineRendered=0;
                QJsonArray codes,tables,formulas;
                for(auto *text:message->richReply->findChildren<QTextBrowser*>()){
                    headings+=text->property("headingCount").toInt();quotes+=text->property("quoteCount").toInt();lists+=text->property("listCount").toInt();
                    inlineMath+=text->property("inlineFormulaCount").toInt();inlineRendered+=text->property("inlineFormulaRendered").toInt();
                    if(text->objectName()=="codexTableText")tables.append(QJsonObject{{"width",text->width()},{"scrollMax",text->horizontalScrollBar()->maximum()},{"scrollValue",text->horizontalScrollBar()->value()}});
                }
                for(auto *code:message->richReply->findChildren<QPlainTextEdit*>("codexCodeText"))
                    codes.append(QJsonObject{{"text",code->toPlainText()},{"width",code->width()},{"scrollMax",code->horizontalScrollBar()->maximum()},{"wrapped",code->lineWrapMode()!=QPlainTextEdit::NoWrap}});
                for(auto *formula:message->richReply->findChildren<QScrollArea*>("codexFormulaBlock"))
                    formulas.append(QJsonObject{{"source",formula->property("formulaSource").toString()},{"rendered",formula->property("formulaRendered").toBool()},{"width",formula->width()},{"scrollMax",formula->horizontalScrollBar()->maximum()}});
                info.insert("headings",headings);info.insert("quotes",quotes);info.insert("lists",lists);
                info.insert("inlineMath",inlineMath);info.insert("inlineRendered",inlineRendered);info.insert("codes",codes);info.insert("tables",tables);info.insert("formulas",formulas);
                info.insert("rules",message->richReply->findChildren<QFrame*>("codexReplyRule").size());
                info.insert("width",message->richReply->width());rich.append(info);
            }
            value.insert("richReplies",rich);
            QJsonObject survivingBlocks;
            for(auto it=streamingProbe.cbegin();it!=streamingProbe.cend();++it)survivingBlocks.insert(it.key(),!it.value().isNull());
            value.insert("streamingBlocks",survivingBlocks);
            value.insert("chatHorizontalMax",scroll->horizontalScrollBar()->maximum());
            value.insert("copiedCode",testAction?testAction->property("copiedCode").toString():QString());
            value.insert("keyboardClipboard",QJsonObject::fromVariantMap(testAction?testAction->property("keyboardClipboard").toMap():QVariantMap()));
        }
        writeJson(path,value);
    }
    MessageWidget *lastReceipt()const{
        for(int i=messageLayout->count()-1;i>=0;--i){
            auto *message=qobject_cast<MessageWidget*>(messageLayout->itemAt(i)->widget());
            if(message && !message->editResult.isEmpty())return message;
        }
        return nullptr;
    }
    void testControl(){
        if(!config.value("testMode").toBool() || !testAction)return;
        const auto value=QJsonDocument::fromJson(testAction->statusTip().toUtf8()).object();const auto op=value.value("op").toString();
        if(historySearchProbe(op,value))return;
        if(op=="licenseDialog")showLicenseDialog();
        else if(op=="licenseClose" && licenseDialog)licenseDialog->accept();
        else if(op=="draft")composer->setPlainText(value.value("text").toString());
        else if(op=="watchStreamingBlock"){
            const auto name=value.value("name").toString();
            const auto turn=value.value("turnId").toString();
            for(auto *message:messageItems)if(message->turnId==turn && message->richReply){
                streamingProbe.insert(name,message->richReply->findChild<QWidget*>(name));
                break;
            }
        }
        else if(op=="checkDelivery")checkOutgoingHistory();
        else if(op=="restoreDelivery" && (outgoing.value("state")=="rejected" || outgoing.value("state")=="checked" ||
                (outgoing.value("state")=="possible" && value.value("confirmed").toBool())))restoreOutgoing();
        else if(op=="inspectReplyTools"){
            const auto action=value.value("action").toString();
            auto *code=messageBody->findChild<QFrame*>("codexCodeBlock");
            auto *table=messageBody->findChild<QTextBrowser*>("codexTableText");
            auto *formula=messageBody->findChild<QScrollArea*>("codexFormulaBlock");
            QJsonObject result;
            if(code && table && formula){
                auto *source=code->findChild<QPlainTextEdit*>("codexCodeText");
                if(action=="wrap")code->findChild<QToolButton*>("codexCodeWrap")->click();
                if(action=="code")code->findChild<QToolButton*>("codexExpandCode")->click();
                if(action=="table")table->findChild<QToolButton*>("codexExpandTable")->click();
                if(action=="zoom"){
                    auto *label=formula->widget();
                    const auto center=label->rect().center();
                    QMouseEvent event(QEvent::MouseButtonRelease,center,label->mapToGlobal(center),
                                      Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(label,&event);
                }
                if(action=="inline" || action=="display"){
                    QWidget *owner=formula,*target=formula->widget();
                    auto point=target->rect().center();
                    if(action=="inline"){
                        for(auto *block:messageBody->findChildren<QTextBrowser*>("codexRichText")){
                            auto cursor=block->document()->find(QString(QChar::ObjectReplacementCharacter));
                            if(cursor.isNull())continue;
                            auto end=block->cursorRect(cursor);
                            cursor.setPosition(cursor.selectionStart());
                            point=end.united(block->cursorRect(cursor)).center();
                            owner=block;target=block->viewport();break;
                        }
                    }
                    owner->setProperty("testCopyTarget",true);
                    QContextMenuEvent menuEvent(QContextMenuEvent::Mouse,point,target->mapToGlobal(point));
                    QApplication::sendEvent(target,&menuEvent);
                    if(auto *menu=owner->findChild<QMenu*>("codexFormulaMenu")){
                        menu->actions().first()->trigger();
                        menu->close();
                    }
                    result.insert("copied",owner->property("copiedSource").toString());
                    owner->setProperty("testCopyTarget",false);
                }
                for(auto *preview:window->findChildren<QDialog*>("codexReplyPreview"))if(preview->isVisible()){
                    result.insert("preview",preview->windowTitle());
                    if(auto *label=preview->findChild<QLabel*>("codexLargeFormula"))
                        result.insert("zoomed",label->width()>formula->widget()->width());
                    preview->close();
                }
                result.insert("pixels",formula->property("formulaPixels").toDouble());
                result.insert("height",source->height());
                result.insert("wrapped",source->lineWrapMode()==QPlainTextEdit::WidgetWidth);
                QJsonArray widths;
                for(auto *frame:table->document()->rootFrame()->childFrames())
                    if(auto *grid=qobject_cast<QTextTable*>(frame))
                        for(const auto &width:grid->format().columnWidthConstraints())widths.append(width.rawValue());
                result.insert("columns",widths);
            }
            writeJson(value.value("path").toString(),result);
        }
        else if(op=="copyCode"){
            const auto frames=messageBody->findChildren<QFrame*>("codexCodeBlock");
            const int index=value.value("index").toInt();if(index>=0 && index<frames.size()){
                auto *code=static_cast<CodeBlock*>(frames[index]);auto writer=code->clipboardWriter;
                code->clipboardWriter=[this](const QString &text){testAction->setProperty("copiedCode",text);};
                code->copy->click();code->clipboardWriter=std::move(writer);
            }
        }
        else if(op=="pasteReplySelection"){
            const auto blocks=messageBody->findChildren<QTextBrowser*>("codexRichText");
            for(auto *block:blocks){
                const auto original=block->textCursor();
                auto cursor=block->document()->find(value.value("start").toString());
                if(cursor.isNull())continue;
                cursor.setPosition(cursor.selectionStart());
                cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
                block->setTextCursor(cursor);
                if(value.value("keyboard").toBool() && QGuiApplication::platformName()=="offscreen"){
                    auto *clipboard=QApplication::clipboard();
                    clipboard->setText("clipboard before copy");
                    block->setFocus();
                    const bool replyFocused=QApplication::focusWidget()==block;
                    qt_handleKeyEvent(window->windowHandle(),QEvent::KeyPress,Qt::Key_C,Qt::ControlModifier);
                    qt_handleKeyEvent(window->windowHandle(),QEvent::KeyRelease,Qt::Key_C,Qt::ControlModifier);
                    const auto copied=clipboard->text();
                    composer->setFocus();
                    const bool composerFocused=QApplication::focusWidget()==composer;
                    qt_handleKeyEvent(window->windowHandle(),QEvent::KeyPress,Qt::Key_V,Qt::ControlModifier);
                    qt_handleKeyEvent(window->windowHandle(),QEvent::KeyRelease,Qt::Key_V,Qt::ControlModifier);
                    testAction->setProperty("keyboardClipboard",QVariantMap{{"replyFocused",replyFocused},
                        {"composerFocused",composerFocused},{"copied",copied}});
                }else{
                    const std::unique_ptr<QMimeData> copied(static_cast<MarkdownBlock*>(block)->createMimeDataFromSelection());
                    composer->insertFromMimeData(copied.get());
                }
                block->setTextCursor(original);
                break;
            }
        }
        else if(op=="select")selectThread(value.value("id").toString(),value.value("title").toString());
        else if(op=="questionPick")selectQuestionOption(value.value("index").toInt(-1));
        else if(op=="questionText")questionInput->setText(value.value("text").toString());
        else if(op=="questionNext")questionNext->click();
        else if(op=="questionBack")questionBack->click();
        else if(op=="questionSkip")questionSkip->click();
        else if(op=="newTab" || op=="new")newConversation();
        else if(op=="activateTab")activateTab(value.value("index").toInt(-1));
        else if(op=="closeTab")closeTab(value.value("index").toInt(-1));
        else if(op=="reopenTab")reopenTab();
        else if(op=="cancelWaiting")cancelWaitingTask();
        else if(op=="tabClick" || op=="tabClose"){
            const int index=value.contains("index")?value.value("index").toInt():tabIndex(value.value("id").toString());
            if(index>=0 && index<tabCount()){
                if(op=="tabClose")closeTab(index);
                else if(auto *button=threadPicker->findChild<QPushButton*>("codexConversationTab"+QString::number(index)))button->click();
            }
        }
        else if(op=="send")submitComposer();
        else if(op=="older" && hasOlder())readHistory(true);
        else if(op=="reloadHistory" && !busy && !loadingHistory)readHistory(false,true);
        else if(op=="retryEdit"){
            if(auto *message=lastReceipt();message && message->retryEdit && !message->retryEdit->isHidden())
                message->retryEdit->click();
        }
        else if(op=="activityToggle"){
            if(auto *activity=turnActivities.value(value.value("turnId").toString(),nullptr))
                if(auto *button=activity->findChild<QToolButton*>("codexActivityToggle"))button->click();
        }
        else if(op=="richScrollTo"){
            const auto widgets=messageBody->findChildren<QWidget*>(value.value("name").toString());
            if(!widgets.isEmpty()){
                stickToBottom=false;scroll->ensureWidgetVisible(widgets.first(),0,12);
            }
        }
        else if(op=="submitClick")sendButton->click();
        else if(op=="showSendMenu")sendButton->customContextMenuRequested(sendButton->rect().center());
        else if(op=="dismissSendMenu")sendButton->findChild<QMenu*>("codexStopReplyMenu")->hide();
        else if(op=="stopFromSendMenu"){
            auto *menu=sendButton->findChild<QMenu*>("codexStopReplyMenu");
            if(menu->isVisible()){menu->hide();menu->actions().first()->trigger();}
        }
        else if(op=="followUpPreference")refreshFollowUpPreference();
        else if(op=="submitKey"){
            const auto mods=value.value("alternate").toBool()?(Qt::ControlModifier|Qt::ShiftModifier):Qt::KeyboardModifiers();
            QKeyEvent key(QEvent::KeyPress,Qt::Key_Return,mods);
            QApplication::sendEvent(composer,&key);
        }
        else if(op=="pasteImage"){
            QMimeData mime;
            QImage image(320,200,QImage::Format_RGB32);
            image.fill(QColor("#e8e8e8"));
            QPainter painter(&image);
            painter.fillRect(QRect(0,0,160,100),QColor("#165dcd"));
            painter.fillRect(QRect(160,0,160,100),QColor("#d53741"));
            painter.fillRect(QRect(0,100,160,100),QColor("#38a651"));
            painter.fillRect(QRect(160,100,160,100),QColor("#e2b42f"));
            painter.end();
            const auto path=value.value("path").toString();
            if(path.isEmpty())mime.setImageData(image);
            else mime.setUrls({QUrl::fromLocalFile(path)});
            if(value.contains("text"))mime.setText(value.value("text").toString());
            composer->insertFromMimeData(&mime);
        }
        else if(op=="removeImage"){
            const auto index=value.value("index").toInt();
            if(auto *item=imageGrid->itemAt(index))
                if(auto *remove=item->widget()->findChild<QToolButton*>("codexImageRemove"))remove->click();
        }
        else if(op=="previewImage"){
            if(auto *item=imageGrid->itemAt(value.value("index").toInt()))
                if(auto *preview=item->widget()->findChild<QToolButton*>("codexImagePreview"))preview->click();
        }
        else if(op=="closeImagePreview"){
            if(auto *dialog=window->findChild<QDialog*>("codexImagePreviewDialog"))dialog->close();
        }
        else if(op=="fixtureFinish" && busy && !activeTurnId.isEmpty())
            backend->call("fixtureFinish",{{"threadId",threadId},{"turnId",activeTurnId}},[](const QJsonObject&,const QString&){});
        else if(op=="queueMenu")queueButton->click();
        else if(op=="queueResume" || op=="queueEdit" || op=="queueFirst"){
            const QString name=op=="queueResume"?"codexQueueResume":(op=="queueEdit"?"codexQueueEdit":"codexQueueFirst");
            QMenu *menu=queueMenu;
            if(op!="queueResume"){
                const auto items=queueMenu->findChildren<QMenu*>(QString(),Qt::FindDirectChildrenOnly);
                menu=items.value(value.value("index").toInt());
            }
            if(menu)for(auto *action:menu->actions())if(action->objectName()==name && action->isEnabled()){
                queueMenu->hide();action->trigger();break;
            }
        }
        else if(op=="interrupt" && busy)interrupt();
        else if(op=="preview"){for(auto *message:messageItems)if(message->role=="assistant"&&!message->code.isNull()){showReview(message->code,message->snapshot,message);break;}}
        else if(op=="editDiff"){
            const auto match=value.value("itemId").toString();
            auto *message=match.isEmpty()?lastReceipt():messageItems.value(match);
            if(!message && !match.isEmpty())for(auto *item:std::as_const(messageItems))
                if(item->itemId.endsWith("/"+match)){message=item;break;}
            if(message && message->editDiff)message->editDiff->click();
        }
        else if(op=="editUndo"){
            if(auto *message=lastReceipt())message->editUndo->click();
        }
        else if(op=="expandDiff" && pages->currentIndex()==1){
            emit diffView->anchorClicked(QUrl(QString("codex-expand:%1").arg(value.value("index").toInt())));
        }
        else if(op=="locateBuildError"){
            if(auto *message=lastReceipt())emit message->buildDetail->linkActivated("codex-error-line");
        }
        else if(op=="retryBuild"){
            if(auto *message=lastReceipt())message->buildRetry->click();
        }
        else if(op=="editLocate"){
            if(pages->currentIndex()==1)
                emit diffView->anchorClicked(QUrl(QString("codex-locate:%1").arg(value.value("index").toInt())));
            else if(auto *message=lastReceipt())message->editLocate->click();
        }
        else if(op=="diffFocus" && pages->currentIndex()==1){
            const int index=value.value("index").toInt();
            diffLocation->setCurrentIndex(index);
            diffView->scrollToAnchor(QString("change-%1").arg(index));
        }
        else if(op=="apply")apply();
        else if(op=="back"){pages->setCurrentIndex(0);clearShownEdit();}
        else if(op=="sourcePreview")selectionButton->click();
        else if(op=="attachSource")attachButton->click();
        else if(op=="clearSelectionAttachment")clearSelectionButton->click();
        else if(op=="detachSource")detachButton->click();
        else if(op=="displayMenu")displayButton->click();
        else if(op=="displayPick"){
            for(auto *option:displayMenu->actions()){
                if(!option->isCheckable() || option->data().toInt()!=value.value("size").toInt())continue;
                displayMenu->hide();option->trigger();break;
            }
        }
        else if(op=="historyMenu")historyButton->click();
        else if(op=="historySearch" && historySearch)historySearch->setText(value.value("text").toString());
        else if(op=="historyProject" && projectFilter)projectFilter->setCurrentIndex(projectFilter->findData(value.value("id").toString()));
        else if(op=="historyOpen" && historyList){
            for(int i=0;i<historyList->count();++i)if(historyList->item(i)->data(Qt::UserRole).toString()==value.value("id").toString()){
                historyList->setCurrentRow(i);
                historyDialog->findChild<QPushButton*>("codexOpenSelectedThread")->click();
                break;
            }
        }
        else if(op=="unlink" && historyDialog)historyDialog->findChild<QPushButton*>("codexUnlinkDocumentThread")->click();
        else if(op=="newProjectMenu")newButton->click();
        else if(op=="newProjectPick"){
            if(auto *menu=newButton->findChild<QMenu*>("codexNewProjectMenu")){
                for(auto *action:menu->actions())if(action->isEnabled() && !action->isSeparator() &&
                   action->objectName()!="codexChooseExisting" && action->data().toString()==value.value("id").toString()){
                    action->trigger();
                    menu->close();
                    break;
                }
            }
        }
        else if(op=="modelMenu")modelButton->click();
        else if(op=="modelMenuClose")modelMenu->hide();
        else if(op=="modelPage")modelMenu->model->click();
        else if(op=="modelBack")modelMenu->back->click();
        else if(op=="modelReset")modelMenu->reset->click();
        else if(op=="speedToggle")modelMenu->speed->click();
        else if(op=="modelFreshnessExpired"){modelsFetched.invalidate();modelRefreshAttempt.invalidate();}
        else if(op=="modelRefresh")modelMenu->refresh->click();
        else if(op=="modelListPick" && modelMenu->list->isVisible()){
            const int row=value.value("row").toInt(-1);
            if(auto *item=modelMenu->list->item(row)){
                modelMenu->list->setCurrentItem(item);
                QKeyEvent event(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                QApplication::sendEvent(modelMenu->list,&event);
            }
        }
        else if(op=="modelSlider" && modelMenu->slider->isVisible()){
            auto *slider=modelMenu->slider;
            if(value.contains("key")){
                const int key=value.value("key").toString()=="left"?Qt::Key_Left:Qt::Key_Right;
                QKeyEvent event(QEvent::KeyPress,key,Qt::NoModifier);
                QApplication::sendEvent(slider,&event);
            }else{
                auto mouse=[slider](QEvent::Type type,int index,Qt::MouseButton button,Qt::MouseButtons buttons){
                    const QPoint tick(slider->positionFor(index),9);
                    QMouseEvent event(type,tick,slider->mapToGlobal(tick),button,buttons,Qt::NoModifier);
                    QApplication::sendEvent(slider,&event);
                };
                const int end=value.value("index").toInt();
                const int start=value.value("from").toInt(end);
                mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                if(start!=end)mouse(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
            }
        }
        else if(op=="modelPick" || op=="effortPick" || op=="speedPick"){
            const auto id=value.value("id").toString();
            if(op=="speedPick")chooseSpeed(id);
            else if(op=="effortPick")chooseEffort(id);
            else if(id.isEmpty())resetModelSelection();
            else chooseModel(id);
            modelMenu->hide();
        }
        else if(op=="composerCollapse")collapseButton->click();
        else if(op=="dragComposer" || op=="composerAuto"){
            const QPoint start=composerGrip->mapToGlobal(composerGrip->rect().center());
            auto dispatch=[this](QEvent::Type type,QPoint position,Qt::MouseButton button,Qt::MouseButtons buttons){
                QMouseEvent event(type,composerGrip->mapFromGlobal(position),position,button,buttons,Qt::NoModifier);
                QApplication::sendEvent(composerGrip,&event);
            };
            if(op=="composerAuto")dispatch(QEvent::MouseButtonDblClick,start,Qt::LeftButton,Qt::LeftButton);
            else{
                const QPoint end=start-QPoint(0,value.value("pixels").toInt());
                dispatch(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
                dispatch(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
                dispatch(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
            }
        }
        else if(op=="chatScrollTop")scroll->verticalScrollBar()->setValue(0);
        else if(op=="jumpLatest" && jumpLatest)jumpLatest->click();
        else if(op=="toolbarContext" && toolbarButton){
            const auto point=toolbarButton->rect().center();
            QContextMenuEvent event(QContextMenuEvent::Mouse,point,toolbarButton->mapToGlobal(point));
            QApplication::sendEvent(toolbarButton,&event);
        }
        else if(op=="toolbarChoose" && toolbarIconMenu){
            toolbarIconMenu->hide();
            toolbarIconMenu->actions().first()->trigger();
        }
        else if(op=="toolbarSetFile"){
            if(auto *picker=window->findChild<QFileDialog*>("codexToolbarIconPicker")){
                const QFileInfo file(value.value("path").toString());
                picker->selectFile(file.absoluteFilePath());
                if(auto *name=picker->findChild<QLineEdit*>("fileNameEdit"))name->setText(file.absoluteFilePath());
                static_cast<QDialog*>(picker)->done(QDialog::Accepted);
            }
        }
        else if(op=="toolbarRestore" && toolbarIconMenu){
            toolbarIconMenu->hide();
            toolbarIconMenu->actions().last()->trigger();
        }
        else if(op=="toolbarClick" && toolbarButton)toolbarButton->click();
        else if(op=="focusComposer")composer->setFocus();
        else if(op=="blurComposer")collapseButton->setFocus();
#if defined(Q_OS_WIN) && QT_CONFIG(accessibility)
        else if(op=="activateAccessibility")QAccessible::setActive(true);
#endif
        else if(op=="probeComposerCaret"){
            QApplication::setActiveWindow(window);
            const int flash=QApplication::cursorFlashTime();
            QApplication::setCursorFlashTime(0);
            collapseButton->setFocus();
            auto *viewport=composer->viewport();
            const auto text=value.value("text").toString();
            composer->setPlainText(text);
            QTextCursor target(composer->document());
            target.setPosition(qBound(0,value.value("position").toInt(),text.size()));
            const auto click=composer->cursorRect(target).center();
            const auto local=viewport->mapTo(window,click);
            const auto global=viewport->mapToGlobal(click);
            static int stamp=0;
            stamp+=1000;
            qt_handleMouseEvent(window->windowHandle(),local,global,Qt::NoButton,Qt::NoButton,QEvent::MouseMove,Qt::NoModifier,stamp);
            const bool ibeam=window->childAt(local)==viewport && viewport->cursor().shape()==Qt::IBeamCursor;
            qt_handleMouseEvent(window->windowHandle(),local,global,Qt::LeftButton,Qt::LeftButton,QEvent::MouseButtonPress,Qt::NoModifier,stamp+1);
            qt_handleMouseEvent(window->windowHandle(),local,global,Qt::NoButton,Qt::LeftButton,QEvent::MouseButtonRelease,Qt::NoModifier,stamp+2);
            const bool focused=composer->hasFocus();
            const int clicked=composer->textCursor().position();
            const auto action=value.value("action").toString();
            if(action=="left"){
                QKeyEvent left(QEvent::KeyPress,Qt::Key_Left,Qt::NoModifier);
                QApplication::sendEvent(composer,&left);
            }else if(action=="paste"){
                QMimeData pasted;pasted.setText(QStringLiteral("粘贴"));composer->insertFromMimeData(&pasted);
            }else if(action=="ime"){
                QInputMethodEvent preedit(QStringLiteral("zhong"),{{QInputMethodEvent::Cursor,5,1,{}}});
                QApplication::sendEvent(composer,&preedit);
                QInputMethodEvent commit;commit.setCommitString(QStringLiteral("中"));
                QApplication::sendEvent(composer,&commit);
            }
            const int position=composer->textCursor().position();
            const auto caret=composer->cursorRect();
            const QPoint offset=viewport->mapTo(composeFrame,QPoint());
            const bool compareTransparent=value.value("transparent").toBool();
            if(compareTransparent)composer->setCanvasColor({});
            const auto focusedImage=composeFrame->grab().toImage();
            collapseButton->setFocus();
            const auto blurredImage=composeFrame->grab().toImage();
            if(compareTransparent)composer->setCanvasColor(sidebarCanvasColor(window->palette().color(QPalette::Window).lightness()<128));
            const auto scale=focusedImage.devicePixelRatio();
            const QRect physical(qFloor((offset.x()+caret.x()-1)*scale),qFloor((offset.y()+caret.y())*scale),
                                 qCeil((composer->cursorWidth()+4)*scale),qCeil(caret.height()*scale));
            int changedPixels=0;
            const auto area=physical.intersected(focusedImage.rect()).intersected(blurredImage.rect());
            for(int y=area.top();y<=area.bottom();++y)for(int x=area.left();x<=area.right();++x){
                if(qAbs(qGray(focusedImage.pixel(x,y))-qGray(blurredImage.pixel(x,y)))>85)++changedPixels;
            }
            const auto path=value.value("path").toString();
            if(!path.isEmpty())focusedImage.save(path);
            QApplication::setCursorFlashTime(flash);
            testAction->setProperty("composerCaretProbe",QVariantMap{{"ibeam",ibeam},{"focused",focused},
                {"clicked",clicked},{"position",position},{"changedPixels",changedPixels},{"dpr",scale},
                {"text",composer->toPlainText()}});
        }
        else if(op=="inspectComposerBorder"){
            const auto image=composeFrame->grab().toImage();
            diagnostic(image.pixelColor(image.width()/2,0));return;
        }
        else if(op=="extendSelection"){
            if(auto *editor=currentTeXEditor()){
                editor->setFocus();
                for(int i=0;i<value.value("lines").toInt();++i){
                    QKeyEvent press(QEvent::KeyPress,Qt::Key_Down,Qt::ShiftModifier);
                    QKeyEvent release(QEvent::KeyRelease,Qt::Key_Down,Qt::ShiftModifier);
                    QApplication::sendEvent(editor,&press);
                    QApplication::sendEvent(editor,&release);
                }
            }
        }
        else if(op=="size"){
            window->resize(value.value("width").toInt(1280),value.value("height").toInt(820));
            window->show();
            if(value.contains("dockWidth"))window->resizeDocks({dock},{value.value("dockWidth").toInt()},Qt::Horizontal);
        }
        else if(op=="darkPalette"){
            QPalette palette=window->palette();
            palette.setColor(QPalette::Window,QColor("#20252E"));
            palette.setColor(QPalette::Base,QColor("#20252E"));
            palette.setColor(QPalette::Text,QColor("#EAF0F8"));
            palette.setColor(QPalette::WindowText,QColor("#EAF0F8"));
            window->setPalette(palette);
        }
        else if(op=="capture"){
            const QString path=value.value("path").toString(config.value("screenshotFile").toString());
            if(!path.isEmpty()){
                QWidget *target=value.value("panelOnly").toBool()?static_cast<QWidget*>(dock):window;
                if(value.value("modelMenuOnly").toBool())target=modelMenu;
                if(value.value("licenseOnly").toBool() && licenseDialog)target=licenseDialog;
                target->grab();
                QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                auto image=target->grab();
                if(value.value("modelMenuOverlay").toBool() && modelMenu->isVisible()){
                    QPainter painter(&image);
                    painter.drawPixmap(modelMenu->mapToGlobal(QPoint())-target->mapToGlobal(QPoint()),modelMenu->grab());
                }
                image.save(path);
            }
        }
        diagnostic();
    }
    bool eventFilter(QObject *object,QEvent *event)override{
        if(object==chatViewport.data() && event->type()==QEvent::Resize)updateJumpLatest();
        if(object==sourceEditor.data() || object==sourceViewport.data()){
            switch(event->type()){
            case QEvent::KeyRelease:
            case QEvent::MouseButtonRelease:
            case QEvent::MouseButtonDblClick:
                queueSourceRefresh();
                break;
            case QEvent::MouseMove:
                if(static_cast<QMouseEvent*>(event)->buttons().testFlag(Qt::LeftButton))queueSourceRefresh();
                break;
            default:
                break;
            }
        }
        if(object==window && event->type()==QEvent::PaletteChange)applyAppearance();
        if(object==pages && event->type()==QEvent::Resize)updateComposerHeightLimit();
        if(object==dock && event->type()==QEvent::Resize){
            preferences->setValue("panel/width",dock->width());
            populatePicker();showSourceState();refreshSpeedOptions();fitQuestionCard();
        }
        if(object==dock && event->type()==QEvent::Close)preferences->setValue("panel/visible",false);
        return QObject::eventFilter(object,event);
    }
    QIcon makeIcon()const{
        QIcon result;for(int scale:{1,2,3}){QPixmap pixmap(24*scale,24*scale);pixmap.setDevicePixelRatio(scale);pixmap.fill(Qt::transparent);
            QPainter p(&pixmap);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);p.setBrush(QColor("#202734"));p.drawEllipse(QRectF(1,1,22,22));
            p.setPen(QPen(Qt::white,1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.drawPolyline(QPolygonF({{8.5,7.5},{4.7,12},{8.5,16.5}}));
            p.drawPolyline(QPolygonF({{15.5,7.5},{19.3,12},{15.5,16.5}}));p.drawLine(QPointF(13.5,6.5),QPointF(10.5,17.5));p.end();result.addPixmap(pixmap);}return result;
    }
};
