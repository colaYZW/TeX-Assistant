// Native rich replies. Executable source remains text; only math is sent to the offline SVG worker.
class FormulaWorker : public QObject {
public:
    using Callback=std::function<void(const QJsonObject&)>;
    QProcess process;
    QTimer deadline;
    QByteArray buffer;
    QCache<QString,QJsonObject> cache{8*1024*1024};
    QHash<QString,QList<Callback>> pending;
    explicit FormulaWorker(QObject *parent):QObject(parent){
        process.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
        process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){args->flags|=CREATE_NO_WINDOW;});
#endif
        connect(&process,&QProcess::readyReadStandardOutput,this,[this]{
            buffer+=process.readAllStandardOutput();
            while(buffer.contains('\n')){
                const auto end=buffer.indexOf('\n');
                auto result=QJsonDocument::fromJson(buffer.left(end)).object();buffer.remove(0,end+1);
                const auto key=result.value("id").toString();
                if(!pending.contains(key))continue;
                cache.insert(key,new QJsonObject(result),qMax(qsizetype(64),result.value("svg").toString().size()*2));
                auto callbacks=pending.take(key);
                for(const auto &callback:callbacks)callback(result);
            }
            if(pending.isEmpty())deadline.stop();else deadline.start(15000);
        });
        connect(&process,&QProcess::readyReadStandardError,this,[this]{process.readAllStandardError();});
        connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError){fail();});
        connect(&process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this]{fail();});
        deadline.setSingleShot(true);
        connect(&deadline,&QTimer::timeout,this,[this]{process.kill();fail();});
        connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{pending.clear();process.kill();});
    }
    ~FormulaWorker() override {process.kill();process.waitForFinished(500);}
    static FormulaWorker *instance(){
        static QPointer<FormulaWorker> worker;
        if(!worker)worker=new FormulaWorker(qApp);
        return worker;
    }
    void request(const QString &tex,bool display,Callback callback){
        const auto key=QString::fromLatin1(QCryptographicHash::hash((display?"D":"I")+tex.toUtf8(),QCryptographicHash::Sha256).toHex());
        if(auto *found=cache.object(key)){const auto result=*found;QTimer::singleShot(0,this,[callback,result]{callback(result);});return;}
        if(pending.contains(key)){pending[key].append(std::move(callback));return;}
        pending[key].append(std::move(callback));
        if(process.state()==QProcess::NotRunning){
            const auto cfg=configuration();
            auto node=cfg.value("mathNode").toString();
            if(node.isEmpty())node=QStandardPaths::findExecutable("node");
            const auto script=cfg.value("applicationRoot").toString()+"/tools/math_worker.cjs";
            if(!QFileInfo(node).isAbsolute() || !QFileInfo(node).isFile() || !QFileInfo(script).isFile()){fail();return;}
            process.start(node,{script});
        }
        auto data=QJsonDocument(QJsonObject{{"id",key},{"tex",tex},{"display",display}}).toJson(QJsonDocument::Compact)+'\n';
        process.write(data);
        deadline.start(15000);
    }
    void fail(){
        deadline.stop();buffer.clear();
        auto callbacks=std::exchange(pending,{});
        for(const auto &list:callbacks)for(const auto &callback:list)callback({{"error","公式暂以源码显示"}});
    }
};

static QImage formulaImage(QJsonObject result,qreal pixels,const QColor &ink,qreal deviceScale){
    auto svg=result.value("svg").toString();
    const qreal ex=pixels*0.442;
    const int width=qCeil(result.value("widthEx").toDouble()*ex*deviceScale);
    const int height=qCeil(result.value("heightEx").toDouble()*ex*deviceScale);
    if(svg.isEmpty() || width<1 || height<1 || width>24000 || height>8000 || qint64(width)*height>16000000)return {};
    svg.replace(QRegularExpression("\\bwidth=\"[\\d.]+ex\""),QString("width=\"%1\"").arg(width));
    svg.replace(QRegularExpression("\\bheight=\"[\\d.]+ex\""),QString("height=\"%1\"").arg(height));
    svg.replace("currentColor",ink.name());
    auto image=QImage::fromData(svg.toUtf8(),"SVG");
    image.setDevicePixelRatio(deviceScale);
    return image;
}

struct ReplyPart {
    enum Kind {Markdown,Code,Table,Formula,Rule};
    Kind kind=Markdown;
    QString text,language;
    bool operator==(const ReplyPart &)const=default;
};

static QList<ReplyPart> replyParts(const QString &source){
    QList<ReplyPart> parts;
    QStringList prose;
    auto flush=[&]{const auto text=prose.join('\n').trimmed();if(!text.isEmpty())parts.append({ReplyPart::Markdown,text,{}});prose.clear();};
    const auto lines=source.split('\n');
    static const QRegularExpression fence("^ {0,3}(`{3,}|~{3,})([^`~]*)$");
    static const QRegularExpression separator("^ {0,3}(?:\\* *\\* *\\*[* ]*|- *- *-[- ]*|_ *_ *_[_ ]*)$");
    static const QRegularExpression tableSeparator("^\\s*\\|?\\s*:?-{3,}:?\\s*(?:\\|\\s*:?-{3,}:?\\s*)+\\|?\\s*$");
    for(int i=0;i<lines.size();++i){
        const auto match=fence.match(lines[i]);
        if(match.hasMatch()){
            flush();QStringList code;
            const QChar marker=match.captured(1).front();
            const int count=match.captured(1).size();
            const QRegularExpression close(QString("^ {0,3}%1{%2,}[ \\t]*$").arg(marker).arg(count));
            while(++i<lines.size() && !close.match(lines[i]).hasMatch())code.append(lines[i]);
            parts.append({ReplyPart::Code,code.join('\n'),match.captured(2).trimmed().section(QRegularExpression("\\s+"),0,0).left(40)});
        }else if(lines[i].trimmed().startsWith("$$") || lines[i].trimmed().startsWith("\\[")){
            flush();const auto first=lines[i].trimmed();const auto end=first.startsWith("$$")?QString("$$"):QString("\\]");
            auto formula=first.mid(2);bool closed=formula.endsWith(end) && formula.size()>=end.size();
            while(!closed && i+1<lines.size()){formula+='\n'+lines[++i];closed=lines[i].trimmed().endsWith(end);}
            if(closed){formula=formula.trimmed();formula.chop(end.size());parts.append({ReplyPart::Formula,formula.trimmed(),{}});}
            else parts.append({ReplyPart::Markdown,first.left(2)+formula,{}});
        }else if(i+1<lines.size() && lines[i].contains('|') && tableSeparator.match(lines[i+1]).hasMatch()){
            flush();QStringList table{lines[i],lines[++i]};
            while(i+1<lines.size() && lines[i+1].contains('|') && !lines[i+1].trimmed().isEmpty())table.append(lines[++i]);
            parts.append({ReplyPart::Table,table.join('\n'),{}});
        }else if(separator.match(lines[i]).hasMatch() && (prose.isEmpty() || prose.last().trimmed().isEmpty())){
            flush();parts.append({ReplyPart::Rule,{},{}});
        }else prose.append(lines[i]);
    }
    flush();return parts;
}

static QDialog *replyPreview(QWidget *owner,const QString &title,const QSize &preferred){
    auto *dialog=new QDialog(owner->window());
    dialog->setObjectName("codexReplyPreview");
    dialog->setWindowTitle(title);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    const auto available=owner->screen()->availableGeometry().size();
    dialog->resize(preferred.boundedTo(available*0.88));
    dialog->setPalette(owner->palette());
    dialog->setStyleSheet(sidebarStyleSheet(owner->palette().color(QPalette::Window).lightness()<128));
    auto *layout=new QVBoxLayout(dialog);
    layout->setContentsMargins(14,14,14,14);
    return dialog;
}

static QMenu *formulaMenu(QWidget *owner,const QString &source){
    auto *menu=new QMenu(owner);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName("codexFormulaMenu");
    menu->addAction("复制 LaTeX",owner,[owner,source]{
        if(owner->property("testCopyTarget").toBool())owner->setProperty("copiedSource",source);
        else QApplication::clipboard()->setText(source);
    });
    return menu;
}

// Windows' overlay scrollbar may fade to black after a palette switch. Keep
// the native hit testing and keyboard behaviour, and paint a persistent thumb.
class ReplyScrollBar final : public QScrollBar {
public:
    explicit ReplyScrollBar(QWidget *parent):QScrollBar(Qt::Horizontal,parent){
        setObjectName("codexReplyHorizontal");
    }
protected:
    void paintEvent(QPaintEvent *)override{
        QStyleOptionSlider option;
        initStyleOption(&option);
        auto handle=style()->subControlRect(QStyle::CC_ScrollBar,&option,QStyle::SC_ScrollBarSlider,this);
        if(!handle.isValid() || maximum()<=minimum())return;
        handle.setHeight(underMouse() || isSliderDown()?6:4);
        handle.moveCenter(QPoint(handle.center().x(),rect().center().y()));
        const bool dark=window()->palette().color(QPalette::Window).lightness()<128;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(dark?QColor("#A6B6CE"):QColor("#7C899E"));
        painter.drawRoundedRect(handle,2,2);
    }
};

class ReplyCodeEditor : public QPlainTextEdit {
public:
    using QPlainTextEdit::QPlainTextEdit;
protected:
    bool event(QEvent *event)override{
        return keepTextSelectionShortcut(event) || QPlainTextEdit::event(event);
    }
};

class CodeBlock : public QFrame {
public:
    QPlainTextEdit *editor;
    QToolButton *copy,*wrap;
    QString code;
    bool expanded;
    std::function<void(const QString&)> clipboardWriter=[](const QString &text){QApplication::clipboard()->setText(text);};
    explicit CodeBlock(const ReplyPart &part,const QFont &font,QWidget *parent,bool preview=false):
        QFrame(parent),code(part.text),expanded(preview){
        setObjectName("codexCodeBlock");setSizePolicy(QSizePolicy::Ignored,expanded?QSizePolicy::Expanding:QSizePolicy::Fixed);
        auto *layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
        auto *header=new QFrame(this);header->setObjectName("codexCodeHeader");
        auto *row=new QHBoxLayout(header);row->setContentsMargins(10,3,5,3);row->setSpacing(2);
        const QString name=part.language.compare("latex",Qt::CaseInsensitive)==0?"LaTeX":part.language.isEmpty()?"代码":part.language;
        auto *language=new QLabel(name,header);
        language->setObjectName("codexCodeLanguage");language->setTextFormat(Qt::PlainText);
        language->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);language->setToolTip(name);
        row->addWidget(language,1);
        wrap=new QToolButton(header);wrap->setObjectName("codexCodeWrap");wrap->setText("换行");
        wrap->setCheckable(true);wrap->setFixedSize(42,26);wrap->setToolTip("自动换行");wrap->setAccessibleName("自动换行");
        row->addWidget(wrap);
        if(!expanded){
            auto *open=new QToolButton(header);open->setObjectName("codexExpandCode");open->setText("展开");
            open->setAccessibleName("展开代码");open->setFixedSize(42,26);row->addWidget(open);
            connect(open,&QToolButton::clicked,this,[this,font,name]{
                auto *preview=replyPreview(this,name+" · 代码",QSize(930,570));
                auto *full=new CodeBlock({ReplyPart::Code,code,name},font,preview,true);
                full->wrap->setChecked(wrap->isChecked());
                preview->layout()->addWidget(full);
                preview->show();
            });
        }
        copy=new QToolButton(header);copy->setObjectName("codexCopyCode");copy->setText("复制代码");
        copy->setAccessibleName("复制代码");copy->setFixedSize(72,26);row->addWidget(copy);
        layout->addWidget(header);
        editor=new ReplyCodeEditor(this);editor->setObjectName("codexCodeText");
        editor->setHorizontalScrollBar(new ReplyScrollBar(editor));
        editor->viewport()->setGraphicsEffect(new GrayscaleTextEffect(editor->viewport()));
        editor->setFrameShape(QFrame::NoFrame);editor->setReadOnly(true);editor->setUndoRedoEnabled(false);
        editor->setLineWrapMode(QPlainTextEdit::NoWrap);
        editor->setVerticalScrollBarPolicy(expanded?Qt::ScrollBarAsNeeded:Qt::ScrollBarAlwaysOff);
        editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        editor->setSizePolicy(QSizePolicy::Ignored,expanded?QSizePolicy::Expanding:QSizePolicy::Fixed);
        editor->setMinimumWidth(0);
        auto mono=font;mono.setFamilies({"Cascadia Mono","Consolas","Microsoft YaHei UI"});mono.setPixelSize(qMax(12,font.pixelSize()-1));
        editor->setFont(mono);editor->setTabStopDistance(QFontMetricsF(mono).horizontalAdvance(' ')*4);
        editor->document()->setDocumentMargin(12);editor->setPlainText(code);
        editor->setAccessibleName((part.language.isEmpty()?QString("代码"):part.language)+" 代码");
        layout->addWidget(editor);
        connect(copy,&QToolButton::clicked,this,[this]{clipboardWriter(code);copy->setText("已复制");
            QTimer::singleShot(1200,copy,[button=QPointer<QToolButton>(copy)]{if(button)button->setText("复制代码");});});
        connect(wrap,&QToolButton::toggled,this,[this](bool enabled){
            editor->setLineWrapMode(enabled?QPlainTextEdit::WidgetWidth:QPlainTextEdit::NoWrap);
            editor->setHorizontalScrollBarPolicy(enabled?Qt::ScrollBarAlwaysOff:Qt::ScrollBarAsNeeded);
            fit();
        });
        connect(editor->document()->documentLayout(),&QAbstractTextDocumentLayout::documentSizeChanged,
                this,[this]{fit();},Qt::QueuedConnection);
        fit();
    }
    void updateCode(const QString &text){
        const int left=editor->horizontalScrollBar()->value();
        if(text.startsWith(code)){
            QTextCursor cursor(editor->document());
            cursor.movePosition(QTextCursor::End);
            cursor.insertText(text.mid(code.size()));
        }else editor->setPlainText(text);
        code=text;
        editor->horizontalScrollBar()->setValue(left);
        fit();
    }
    void fit(){
        if(expanded)return;
        const bool wrapped=wrap->isChecked();
        int textHeight=24;
        if(wrapped){
            auto *layout=editor->document()->documentLayout();
            for(auto block=editor->document()->begin();block.isValid() && textHeight<120000;block=block.next())
                textHeight+=qCeil(layout->blockBoundingRect(block).height());
        }else textHeight+=qCeil(editor->blockCount()*QFontMetricsF(editor->font()).lineSpacing());
        const int scrollHeight=!wrapped && editor->horizontalScrollBar()->maximum()>0?editor->horizontalScrollBar()->sizeHint().height():0;
        const int height=qMin(120000,textHeight+scrollHeight+2);
        if(editor->minimumHeight()!=height || editor->maximumHeight()!=height)editor->setFixedHeight(height);
    }
protected:
    void resizeEvent(QResizeEvent *event)override{QFrame::resizeEvent(event);QTimer::singleShot(0,this,[this]{fit();});}
};

class MathBlock : public QScrollArea {
public:
    QLabel *image=nullptr;
    explicit MathBlock(const QString &tex,const QFont &font,const QColor &ink,QWidget *parent):
        QScrollArea(parent),formulaFont(font),formulaInk(ink){
        setObjectName("codexFormulaBlock");setFrameShape(QFrame::NoFrame);setWidgetResizable(false);
        setHorizontalScrollBar(new ReplyScrollBar(this));
        setAlignment(Qt::AlignHCenter|Qt::AlignTop);
        setMinimumWidth(0);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        image=new QLabel;image->setFont(font);image->setTextFormat(Qt::PlainText);image->setText(tex);
        image->setTextInteractionFlags(Qt::TextSelectableByMouse);image->setMargin(5);
        image->setAccessibleName("公式："+tex);image->setToolTip(tex);image->adjustSize();setWidget(image);
        image->installEventFilter(this);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("独立公式，按 Enter 放大，右键复制 LaTeX");
        setProperty("formulaSource",tex);setProperty("formulaRendered",false);
        fit();
        FormulaWorker::instance()->request(tex,true,[guard=QPointer<QScrollArea>(this)](const QJsonObject &result){
            if(!guard)return;
            auto *self=static_cast<MathBlock*>(guard.data());
            self->formulaResult=result;
            self->renderFormula();
        });
    }
    void fit(){
        const int bar=image->width()>viewport()->width()?horizontalScrollBar()->sizeHint().height():0;
        setFixedHeight(image->height()+bar+6);
    }
protected:
    bool eventFilter(QObject *watched,QEvent *event)override{
        if(watched==image && event->type()==QEvent::ContextMenu){
            auto *request=static_cast<QContextMenuEvent*>(event);
            formulaMenu(this,latex())->popup(request->globalPos());
            return true;
        }
        if(watched==image && event->type()==QEvent::MouseButtonRelease && property("formulaRendered").toBool() &&
           static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton){
            showFormula();
            return true;
        }
        return QScrollArea::eventFilter(watched,event);
    }
    void keyPressEvent(QKeyEvent *event)override{
        if(event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter){showFormula();return;}
        QScrollArea::keyPressEvent(event);
    }
    bool event(QEvent *event)override{
        const bool handled=QScrollArea::event(event);
        if(event->type()==QEvent::DevicePixelRatioChange && !formulaResult.isEmpty())
            QTimer::singleShot(0,this,[this]{renderFormula();});
        return handled;
    }
    void resizeEvent(QResizeEvent *event)override{
        QScrollArea::resizeEvent(event);
        if(event->oldSize().width()!=event->size().width() && !formulaResult.isEmpty())renderFormula();
        fit();
    }
private:
    QJsonObject formulaResult;
    QFont formulaFont;
    QColor formulaInk;
    qreal drawnPixels=0,drawnDpr=0;
    QString latex()const{return "\\[\n"+property("formulaSource").toString()+"\n\\]";}
    void showFormula(){
        const auto size=formulaFont.pixelSize()*1.7;
        const auto enlarged=formulaImage(formulaResult,size,formulaInk,devicePixelRatioF());
        auto *dialog=replyPreview(this,"公式",QSize(880,330));
        auto *area=new QScrollArea(dialog);
        area->setObjectName("codexPreviewScroll");area->setAlignment(Qt::AlignCenter);
        auto *label=new QLabel;
        label->setObjectName("codexLargeFormula");
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if(enlarged.isNull())label->setText(latex());
        else label->setPixmap(QPixmap::fromImage(enlarged));
        label->adjustSize();
        area->setWidget(label);
        auto *copy=new QToolButton(dialog);
        copy->setObjectName("codexCopyCode");copy->setText("复制 LaTeX");
        connect(copy,&QToolButton::clicked,dialog,[text=latex(),copy]{
            QApplication::clipboard()->setText(text);copy->setText("已复制");
        });
        auto *layout=static_cast<QVBoxLayout*>(dialog->layout());
        layout->addWidget(area,1);layout->addWidget(copy,0,Qt::AlignRight);
        dialog->show();
    }
    void renderFormula(){
        const qreal natural=formulaFont.pixelSize();
        const qreal minimum=qMax(13.0,natural*0.82);
        const qreal widthPerPixel=formulaResult.value("widthEx").toDouble()*0.442;
        const auto pixels=widthPerPixel>0?qBound(minimum,(viewport()->width()-12)/widthPerPixel,natural):natural;
        const auto dpr=devicePixelRatioF();
        if(qFuzzyCompare(drawnPixels,pixels) && qFuzzyCompare(drawnDpr,dpr))return;
        drawnPixels=pixels;drawnDpr=dpr;
        const auto rendered=formulaImage(formulaResult,pixels,formulaInk,dpr);
        if(!rendered.isNull()){
            image->setPixmap(QPixmap::fromImage(rendered));
            image->setCursor(Qt::PointingHandCursor);
            image->setToolTip("点击放大，右键复制 LaTeX");
            image->adjustSize();
            setProperty("formulaPixels",pixels);
            setProperty("formulaRendered",true);
        }else image->setToolTip("公式暂以源码显示："+property("formulaSource").toString());
        fit();
    }
};

class MarkdownBlock : public GrowingBrowser {
public:
    QString source;
    QString tableMarkdown;
    QToolButton *expand=nullptr;
    QFont textFont;
    QColor ink;
    bool wide;
    struct InlineMath{QString token,tex;};
    QList<InlineMath> maths;
    QHash<QString,QJsonObject> mathResults;
    QSet<QString> waitingForMath;
    bool mathPaintPending=false;
    explicit MarkdownBlock(const QString &text,bool table,const QFont &font,const QColor &color,QWidget *parent,bool preview=false):
        GrowingBrowser(parent),textFont(font),ink(color),wide(table){
        setObjectName(table?"codexTableText":"codexRichText");
        setHorizontalScrollBar(new ReplyScrollBar(this));
        setMinimumWidth(0);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        setFont(font);document()->setDefaultFont(font);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        if(table && !preview){
            expand=new QToolButton(this);
            expand->setObjectName("codexExpandTable");
            expand->setText("展开表格");expand->setFixedSize(68,24);
            setViewportMargins(0,expand->height()+2,0,0);
            connect(expand,&QToolButton::clicked,this,[this]{
                auto *dialog=replyPreview(this,"表格",QSize(980,580));
                auto *area=new QScrollArea(dialog);
                area->setObjectName("codexPreviewScroll");
                area->setWidgetResizable(true);
                auto *table=new MarkdownBlock(tableMarkdown,true,textFont,ink,area,true);
                area->setWidget(table);
                dialog->layout()->addWidget(area);
                dialog->show();
            });
        }
        connect(horizontalScrollBar(),&QScrollBar::rangeChanged,this,[this]{adjustHeight();},Qt::QueuedConnection);
        updateMarkdown(text);
    }
    QMimeData *createMimeDataFromSelection()const override{
        const auto selection=textCursor().selection();
        auto text=selection.toPlainText();
        if(!text.contains(QChar::ObjectReplacementCharacter))
            return GrowingBrowser::createMimeDataFromSelection();

        // Copy rendered inline math as LaTeX and keep the surrounding selection as text.
        QTextDocument copy;
        QTextCursor cursor(&copy);
        cursor.insertFragment(selection);
        QList<QPair<int,QString>> formulas;
        for(auto block=copy.begin();block.isValid();block=block.next()){
            for(auto it=block.begin();!it.atEnd();++it){
                const auto fragment=it.fragment();
                const auto format=fragment.charFormat().toImageFormat();
                if(!format.isValid() || !format.name().startsWith("codex-math:"))continue;
                for(int offset=0;offset<fragment.length();++offset)
                    formulas.append({fragment.position()+offset,format.toolTip()});
            }
        }
        for(auto it=formulas.crbegin();it!=formulas.crend();++it){
            cursor.setPosition(it->first);
            cursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);
            cursor.insertText("$"+it->second+"$",QTextCharFormat());
        }
        auto *mime=new QMimeData;
        mime->setText(copy.toPlainText());
        return mime;
    }
    void updateMarkdown(const QString &text){
        if(expand)tableMarkdown=text;
        source=text;
        maths.clear();
        parseMath();
        paintDocument();
        for(const auto &math:maths){
            const auto tex=math.tex;
            if(mathResults.contains(tex) || waitingForMath.contains(tex))continue;
            waitingForMath.insert(tex);
            FormulaWorker::instance()->request(tex,false,[guard=QPointer<QTextBrowser>(this),tex](const QJsonObject &result){
                if(!guard)return;
                auto *self=static_cast<MarkdownBlock*>(guard.data());
                self->waitingForMath.remove(tex);
                self->mathResults.insert(tex,result);
                if(self->mathPaintPending)return;
                self->mathPaintPending=true;
                QTimer::singleShot(16,self,[self]{
                    self->mathPaintPending=false;
                    self->paintDocument();
                });
            });
        }
    }
    void paintDocument(){
        const int left=horizontalScrollBar()->value();
        const auto selection=textCursor();
        const auto selectedText=selection.selectedText();
        const int anchor=selection.anchor(),position=selection.position();
        updatingDocument=true;
        document()->setLayoutEnabled(false);
        document()->setMarkdown(source,QTextDocument::MarkdownFeatures::fromInt(QTextDocument::MarkdownDialectGitHub|QTextDocument::MarkdownNoHTML));
        QTextCursor all(document());all.select(QTextCursor::Document);QTextCharFormat color;color.setForeground(ink);all.mergeCharFormat(color);
        const bool dark=ink.lightness()>150;
        int headings=0,quotes=0,lists=0;
        QList<QPair<int,int>> codeSpans,links;
        for(auto block=document()->begin();block.isValid();block=block.next()){
            auto format=block.blockFormat();
            const int heading=format.headingLevel();
            const int quote=format.intProperty(QTextFormat::BlockQuoteLevel);
            format.setLineHeight(142,QTextBlockFormat::ProportionalHeight);
            format.setTopMargin(heading?12:0);
            format.setBottomMargin(block.next().isValid()?(heading?8:block.textList()?4:10):0);
            if(quote){format.setLeftMargin(16);format.setRightMargin(6);++quotes;}
            QTextCursor cursor(block);cursor.setBlockFormat(format);
            if(heading){
                QTextCharFormat emphasis;emphasis.setProperty(QTextFormat::FontPixelSize,textFont.pixelSize()*(heading==1?1.4:heading==2?1.2:1.08));
                emphasis.setFontWeight(QFont::DemiBold);cursor.select(QTextCursor::BlockUnderCursor);cursor.mergeCharFormat(emphasis);++headings;
            }
            if(block.textList())++lists;
            for(auto it=block.begin();!it.atEnd();++it){
                const auto fragment=it.fragment();if(!fragment.isValid())continue;
                if(fragment.charFormat().fontFixedPitch())codeSpans.append({fragment.position(),fragment.length()});
                if(fragment.charFormat().isAnchor())links.append({fragment.position(),fragment.length()});
            }
        }
        for(const auto &[start,length]:codeSpans){
            QTextCursor code(document());code.setPosition(start);code.setPosition(start+length,QTextCursor::KeepAnchor);
            QTextCharFormat style;style.setBackground(dark?QColor("#303743"):QColor("#F0F2F5"));
            style.setFontFamilies({"Cascadia Mono","Consolas","Microsoft YaHei UI"});style.setProperty(QTextFormat::FontPixelSize,qMax(12,textFont.pixelSize()-1));code.mergeCharFormat(style);
        }
        for(const auto &[start,length]:links){
            QTextCursor link(document());link.setPosition(start);link.setPosition(start+length,QTextCursor::KeepAnchor);
            QTextCharFormat style;style.setForeground(dark?QColor("#9DBDFF"):QColor("#2857B4"));style.setFontUnderline(true);link.mergeCharFormat(style);
        }
        setProperty("headingCount",headings);setProperty("quoteCount",quotes);setProperty("listCount",lists);
        int rendered=0;
        for(const auto &math:maths){
            QTextCursor cursor=document()->find(math.token);if(cursor.isNull())continue;
            auto image=formulaImage(mathResults.value(math.tex),textFont.pixelSize(),ink,devicePixelRatioF());
            if(image.isNull()){cursor.insertText(math.tex);continue;}
            const QUrl url("codex-math:"+math.token);
            document()->addResource(QTextDocument::ImageResource,url,image);
            const auto size=image.deviceIndependentSize();
            QTextImageFormat imageFormat;imageFormat.setName(url.toString());imageFormat.setWidth(size.width());imageFormat.setHeight(size.height());
            imageFormat.setVerticalAlignment(QTextCharFormat::AlignMiddle);imageFormat.setToolTip(math.tex);
            cursor.insertImage(imageFormat);++rendered;
        }
        setProperty("inlineFormulaCount",maths.size());setProperty("inlineFormulaRendered",rendered);
        const auto frames=document()->rootFrame()->childFrames();
        for(auto *frame:frames)if(auto *table=qobject_cast<QTextTable*>(frame)){
            auto format=table->format();format.setCellPadding(4);format.setCellSpacing(0);format.setBorder(1);
            format.setBorderBrush(dark?QColor("#48515E"):QColor("#DFE4EB"));format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
            format.setHeaderRowCount(1);table->setFormat(format);
            for(int col=0;col<table->columns();++col){auto cell=table->cellAt(0,col);auto header=cell.format();header.setBackground(dark?QColor("#303743"):QColor("#F4F6F8"));cell.setFormat(header);}
            measureColumns(table);
        }
        resizeTables();
        document()->setLayoutEnabled(true);
        updatingDocument=false;
        if(!selectedText.isEmpty() && qMax(anchor,position)<document()->characterCount()){
            QTextCursor restored(document());
            restored.setPosition(anchor);
            restored.setPosition(position,QTextCursor::KeepAnchor);
            if(restored.selectedText()==selectedText)setTextCursor(restored);
        }else setTextCursor(QTextCursor(document()));
        horizontalScrollBar()->setValue(left);
        adjustHeight();
    }
protected:
    void contextMenuEvent(QContextMenuEvent *event)override{
        if(!maths.isEmpty()){
            const auto point=event->pos();
            const auto position=cursorForPosition(point).position();
            for(const auto index:{position,position-1}){
                if(index<0 || document()->characterAt(index)!=QChar::ObjectReplacementCharacter)continue;
                QTextCursor cursor(document());cursor.setPosition(index);
                const auto start=cursorRect(cursor);
                cursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);
                const auto image=cursor.charFormat().toImageFormat();
                if(!image.name().startsWith("codex-math:"))continue;
                if(!start.united(cursorRect(cursor)).contains(point))continue;
                formulaMenu(this,"$"+image.toolTip()+"$")->popup(event->globalPos());
                return;
            }
        }
        GrowingBrowser::contextMenuEvent(event);
    }
    bool event(QEvent *event)override{
        const bool handled=GrowingBrowser::event(event);
        if(event->type()==QEvent::DevicePixelRatioChange && !maths.isEmpty())
            QTimer::singleShot(0,this,[this]{paintDocument();});
        return handled;
    }
    int contentHeight()const override{
        const int bar=horizontalScrollBar()->maximum()>0?horizontalScrollBar()->sizeHint().height():0;
        return GrowingBrowser::contentHeight()+bar+2+viewportMargins().top();
    }
    void resizeEvent(QResizeEvent *event)override{
        // A QTextDocument may exceed the viewport for tables/formulas, but the widget never does.
        const int left=horizontalScrollBar()->value();
        QTextBrowser::resizeEvent(event);
        if(expand)expand->move(qMax(0,width()-expand->width()),0);
        if(document()->textWidth()!=viewport()->width())document()->setTextWidth(viewport()->width());
        resizeTables();
        horizontalScrollBar()->setValue(left);
        adjustHeight();
    }
    void paintEvent(QPaintEvent *event)override{
        GrowingBrowser::paintEvent(event);
        if(!property("quoteCount").toInt())return;
        QPainter painter(viewport());painter.setPen(QPen(ink.lightness()>150?QColor("#667384"):QColor("#CDD4DE"),3));
        for(auto block=document()->begin();block.isValid();block=block.next())if(block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel)>0){
            const auto rect=document()->documentLayout()->blockBoundingRect(block).translated(-horizontalScrollBar()->value(),-verticalScrollBar()->value());
            const auto x=6-horizontalScrollBar()->value();
            painter.drawLine(QPointF(x,rect.top()),QPointF(x,rect.bottom()));
        }
    }
private:
    QList<int> minimumWidths,headingWidths,preferredWidths;
    void measureColumns(QTextTable *table){
        const int em=textFont.pixelSize();
        minimumWidths.fill(0,table->columns());
        headingWidths.fill(0,table->columns());
        preferredWidths.fill(0,table->columns());
        const int padding=2*qCeil(table->format().cellPadding())+3;
        // Measure once per content update. Resizing only redistributes the column widths.
        for(int column=0;column<table->columns();++column){
            int widestFormula=0,widestText=0,heading=0;
            for(int row=0;row<table->rows();++row){
                const auto cell=table->cellAt(row,column);
                const auto last=cell.lastCursorPosition().position();
                for(auto block=cell.firstCursorPosition().block();block.isValid() && block.position()<=last;block=block.next()){
                    int lineWidth=0;
                    for(auto it=block.begin();!it.atEnd();++it){
                        const auto fragment=it.fragment();
                        const auto format=fragment.charFormat();
                        if(format.isImageFormat()){
                            const int width=qCeil(format.toImageFormat().width());
                            widestFormula=qMax(widestFormula,width);lineWidth+=width;
                        }else lineWidth+=qCeil(QFontMetricsF(format.font().resolve(textFont)).horizontalAdvance(fragment.text()));
                    }
                    if(row==0)heading=qMax(heading,lineWidth);
                    widestText=qMax(widestText,lineWidth);
                }
            }
            minimumWidths[column]=padding+qMax(widestFormula,qBound(2*em,widestText,em*9/2));
            headingWidths[column]=qMax(minimumWidths[column],padding+qMin(heading,14*em));
            preferredWidths[column]=qMax(minimumWidths[column],padding+qMin(widestText,22*em));
        }
    }
    void resizeTables(){
        if(!wide || minimumWidths.isEmpty())return;
        for(auto *frame:document()->rootFrame()->childFrames())if(auto *table=qobject_cast<QTextTable*>(frame)){
            auto format=table->format();
            const int columns=table->columns();
            if(columns!=minimumWidths.size())continue;
            int remaining=viewport()->width()-columns-2;
            auto sizes=minimumWidths;
            for(const auto size:minimumWidths)remaining-=size;
            // Protect short headings before giving the rest of the space to longer cells.
            const auto stretch=[&](const QList<int> &goal){
                int demand=0;
                for(int col=0;col<columns;++col)demand+=goal[col]-sizes[col];
                int budget=qMin(remaining,demand);
                for(int col=0;col<columns && budget>0;++col){
                    const int need=goal[col]-sizes[col];
                    const int extra=int(qint64(budget)*need/demand);
                    sizes[col]+=extra;
                    budget-=extra;remaining-=extra;demand-=need;
                }
            };
            stretch(headingWidths);
            stretch(preferredWidths);
            QList<QTextLength> widths;
            for(int i=0;i<columns;++i){
                const int spare=qMax(0,remaining)/(columns-i);
                widths.append(QTextLength(QTextLength::FixedLength,sizes[i]+spare));
                remaining-=spare;
            }
            if(format.columnWidthConstraints()!=widths){format.setColumnWidthConstraints(widths);table->setFormat(format);}
        }
    }
    void parseMath(){
        QString output;
        for(int i=0;i<source.size();){
            if(source[i]=='`'){
                int count=1;while(i+count<source.size() && source[i+count]=='`')++count;
                auto close=source.indexOf(QString(count,'`'),i+count);
                while(close>=0 && ((close>0 && source[close-1]=='`') || (close+count<source.size() && source[close+count]=='`')))
                    close=source.indexOf(QString(count,'`'),close+count);
                const int end=close<0?i+count:close+count;output+=source.mid(i,end-i);i=end;continue;
            }
            const bool slash=source.mid(i,2)=="\\(";
            const bool dollar=source[i]=='$' && (i==0 || source[i-1]!='\\') && i+1<source.size() && !source[i+1].isSpace() && source[i+1]!='$';
            if(slash || dollar){
                const int opening=slash?2:1;const auto closing=slash?QString("\\)"):QString("$");
                auto close=source.indexOf(closing,i+opening);
                while(close>0 && !slash && source[close-1]=='\\')close=source.indexOf(closing,close+1);
                if(close>i+opening && (slash || (!source[close-1].isSpace() && !source.mid(i,close-i).contains('\n') &&
                   (close+1==source.size() || !source[close+1].isDigit())))){
                    const auto tex=source.mid(i+opening,close-i-opening);
                    const auto formulaId=QString::fromLatin1(QCryptographicHash::hash(tex.toUtf8(),QCryptographicHash::Sha256).toHex().left(12));
                    const auto token="CXFORMULA"+QString::number(maths.size())+formulaId;
                    maths.append({token,tex});output+=token;i=close+closing.size();continue;
                }
            }
            output+=source[i++];
        }
        source=output;
    }
};

class RichReply : public QWidget {
public:
    QVBoxLayout *body;
    QString content;
    QList<ReplyPart> renderedParts;
    QFont textFont;
    QColor ink;
    std::function<void()> changed;
    explicit RichReply(const QFont &font,const QColor &color,QWidget *parent):QWidget(parent),textFont(font),ink(color){
        setObjectName("codexRichReply");setMinimumWidth(0);setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        body=new QVBoxLayout(this);body->setContentsMargins(0,0,0,0);body->setSpacing(12);
    }
    void setContent(const QString &text,bool force=false){
        if(text==content && !force)return;
        content=text;const auto parts=replyParts(text);
        int unchanged=0;
        if(!force)while(unchanged<parts.size() && unchanged<renderedParts.size() && parts[unchanged]==renderedParts[unchanged])++unchanged;
        // Streaming commonly changes only the final block. Keep that widget and its scroll state.
        if(!force)while(unchanged<parts.size() && unchanged<renderedParts.size()){
            const auto &part=parts[unchanged];
            const auto &previous=renderedParts[unchanged];
            if(part.kind!=previous.kind || part.language!=previous.language)break;
            if(part!=previous){
                auto *widget=body->itemAt(unchanged)->widget();
                if(part.kind==ReplyPart::Code)static_cast<CodeBlock*>(widget)->updateCode(part.text);
                else if(part.kind==ReplyPart::Markdown || part.kind==ReplyPart::Table)
                    static_cast<MarkdownBlock*>(widget)->updateMarkdown(part.text);
                else break;
            }
            ++unchanged;
        }
        while(body->count()>unchanged){auto *item=body->takeAt(body->count()-1);delete item->widget();delete item;}
        for(int i=unchanged;i<parts.size();++i){
            const auto &part=parts[i];
            QWidget *widget=nullptr;
            if(part.kind==ReplyPart::Code)widget=new CodeBlock(part,textFont,this);
            else if(part.kind==ReplyPart::Formula)widget=new MathBlock(part.text,textFont,ink,this);
            else if(part.kind==ReplyPart::Rule){auto *rule=new QFrame(this);rule->setObjectName("codexReplyRule");rule->setFixedHeight(1);widget=rule;}
            else widget=new MarkdownBlock(part.text,part.kind==ReplyPart::Table,textFont,ink,this);
            body->addWidget(widget);
        }
        renderedParts=parts;updateGeometry();if(changed)changed();
    }
protected:
    bool event(QEvent *event)override{
        const bool result=QWidget::event(event);
        if(event->type()==QEvent::LayoutRequest && changed)changed();
        return result;
    }
};

class CenteredAttachmentButton : public QPushButton {
public:
    using QPushButton::QPushButton;
protected:
    void paintEvent(QPaintEvent *)override{
        QStyleOptionButton option;initStyleOption(&option);const auto label=option.text;const auto glyph=option.icon;
        option.text.clear();option.icon={};QPainter painter(this);style()->drawControl(QStyle::CE_PushButton,&option,&painter,this);
        auto bounds=rect().adjusted(7,0,-7,0);const int iconWidth=glyph.isNull()?0:iconSize().width();
        if(iconWidth){glyph.paint(&painter,QRect(bounds.left(),(height()-iconSize().height())/2,iconWidth,iconSize().height()),Qt::AlignCenter,isEnabled()?QIcon::Normal:QIcon::Disabled);bounds.setLeft(bounds.left()+iconWidth+6);}
        painter.setFont(font());painter.setPen(palette().color(isEnabled()?QPalette::Active:QPalette::Disabled,QPalette::ButtonText));
        painter.drawText(bounds,Qt::AlignLeft|Qt::AlignVCenter|Qt::TextSingleLine,fontMetrics().elidedText(label,Qt::ElideRight,bounds.width()));
    }
};
