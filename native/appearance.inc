static QColor sidebarCanvasColor(bool dark) {
    return QColor(dark ? "#1C2027" : "#FFFFFF");
}

static QString sidebarStyleSheet(bool dark) {
    const QString canvas = sidebarCanvasColor(dark).name();
    const QString surface = dark ? "#29313C" : "#F3F5F8";
    const QString rule = dark ? "#454F5F" : "#DDE3EC";
    const QString ink = dark ? "#EAF0F8" : "#1B1B1B";
    const QString muted = dark ? "#BAC5D5" : "#5B687D";
    const QString accent = dark ? "#99BBFF" : "#255CB5";
    const QString selection = dark ? "#273B59" : "#EBF2FF";
    const QString error = dark ? "#FFB0A9" : "#A43332";
    const QString userBubble = dark ? "#263E5F" : "#E7F0FF";
    return QString::fromUtf8(R"css(
        QWidget#codexSidebarRoot, QFrame#codexHeader {
            background: %1; color: %4;
        }
        QFrame#codexHeader { border-bottom: 1px solid %3; }
        QDialog#codexChatChooser, QFrame#codexFindBar {
            color: %4; background: %1;
        }
        QDialog#codexChatChooser QComboBox, QDialog#codexChatChooser QLineEdit,
        QFrame#codexFindBar QLineEdit {
            background: %2; color: %4; border: 1px solid %3; padding: 6px 8px; border-radius: 7px;
        }
        QDialog#codexChatChooser QListWidget {
            outline: none; border: 1px solid %3; border-radius: 8px;
            background: %1; color: %4; selection-background-color: %7; selection-color: %4;
        }
        QDialog#codexChatChooser QListWidget::item:hover { background: %2; }
        QDialog#codexChatChooser QPushButton, QFrame#codexFindBar QToolButton {
            background: transparent; color: %5; border: 1px solid transparent; border-radius: 7px;
        }
        QDialog#codexChatChooser QPushButton { padding: 6px 10px; font-size: 13px; }
        QDialog#codexChatChooser QPushButton:hover, QFrame#codexFindBar QToolButton:hover { background: %2; color: %4; }
        QDialog#codexChatChooser QPushButton#codexOpenSelectedThread { background: %6; color: %1; }
        QDialog#codexChatChooser QPushButton#codexOpenSelectedThread:disabled,
        QDialog#codexChatChooser QPushButton:disabled { background: %2; color: %5; }
        QLabel#codexHistoryStatus, QFrame#codexFindBar QLabel { color: %5; font-size: 12px; }
        QFrame#codexFindBar { border-bottom: 1px solid %3; }
        QScrollArea#codexChatScroll > QScrollBar:vertical,
        QScrollArea#codexChatScroll QScrollBar:vertical {
            width: 9px; background: transparent; margin: 2px 0;
        }
        QScrollArea#codexChatScroll QScrollBar::handle:vertical {
            background: %3; margin: 0 2px; min-height: 24px; border-radius: 2px;
        }
        QScrollArea#codexChatScroll QScrollBar::handle:vertical:hover { background: %5; }
        QScrollArea#codexChatScroll QScrollBar::add-line:vertical,
        QScrollArea#codexChatScroll QScrollBar::sub-line:vertical { height: 0; }
        QScrollArea#codexChatScroll QScrollBar::add-page:vertical,
        QScrollArea#codexChatScroll QScrollBar::sub-page:vertical { background: transparent; }
        QWidget#codexSidebarRoot QLabel { color: %4; }
        QLabel#codexWelcomeHint, QLabel#codexPreviewNote {
            color: %5;
        }
        QLabel#codexStatus { color: %5; font-size: 11px; }
        QLabel#codexStatus[problem="true"] { color: %8; }
        QLabel#codexRunStatus { color: %5; font-size: 11px; }
        QLabel#codexRunStatus[active="true"] { color: %6; }
        QLabel#codexRunStatus[problem="true"] { color: %8; }
        QLabel#codexWelcomeTitle { font-size: 18px; font-weight: 600; }
        QFrame#codexUserBubble { background: %9; border-radius: 15px; }
        QScrollArea#codexChatScroll, QWidget#codexMessageBody,
        QTextBrowser#codexMessageText, QTextBrowser#codexActivityText { background: transparent; border: 0; }
        QTextBrowser#codexMessageText { color: %4; }
        QTextBrowser#codexRichText, QTextBrowser#codexTableText {
            background: transparent; border: 0; color: %4; selection-background-color: %7;
        }
        QFrame#codexCodeBlock { background: %2; border: 1px solid %3; border-radius: 10px; }
        QFrame#codexCodeHeader { background: transparent; border-bottom: 1px solid %3; }
        QLabel#codexCodeLanguage { color: %5; font-size: 12px; }
        QPlainTextEdit#codexCodeText { color: %4; background: transparent; border: 0; }
        QToolButton#codexCopyCode, QToolButton#codexCodeWrap, QToolButton#codexExpandCode, QToolButton#codexExpandTable {
            color: %5; background: transparent; border: 1px solid transparent;
            border-radius: 5px; padding: 2px 6px; font-size: 12px;
        }
        QToolButton#codexCopyCode:hover, QToolButton#codexCodeWrap:hover, QToolButton#codexExpandCode:hover,
        QToolButton#codexExpandTable:hover { color: %4; border-color: %3; }
        QToolButton#codexCodeWrap:checked { background: %7; color: %6; }
        QToolButton#codexCopyCode:focus, QToolButton#codexCodeWrap:focus, QToolButton#codexExpandCode:focus,
        QToolButton#codexExpandTable:focus { border-color: %6; }
        QDialog#codexReplyPreview, QDialog#codexReplyPreview QLabel#codexLargeFormula,
        QScrollArea#codexPreviewScroll, QScrollArea#codexPreviewScroll > QWidget { background: %1; color: %4; border: 0; }
        QScrollArea#codexFormulaBlock, QScrollArea#codexFormulaBlock > QWidget > QLabel { background: transparent; border: 0; }
        QScrollBar#codexReplyHorizontal:horizontal {
            background-color: %2; border: 0; height: 10px; margin: 0 4px;
        }
        QScrollBar#codexReplyHorizontal::handle:horizontal {
            min-width: 22px;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
        QFrame#codexReplyRule { background: %3; border: 0; }
        QTextBrowser#codexActivityText { color: %5; font-size: 13px; }
        QFrame#codexTurnActivity { border-bottom: 1px solid %3; }
        QToolButton#codexActivityToggle {
            color: %5; background: transparent; border: 1px solid transparent;
            border-radius: 5px; padding: 3px 5px 3px 0; font-size: 13px;
        }
        QToolButton#codexActivityToggle:hover { color: %4; }
        QToolButton#codexActivityToggle:focus { border-color: %6; }
        QFrame#codexComposeFrame { border: 1px solid %3; border-radius: 16px; background: %1; }
        QPlainTextEdit#codexComposer { color: %4; background: transparent; border: 0; }
        QFrame#codexSourceRow { background: %2; border: 1px solid %2; border-radius: 7px; }
        QFrame#codexSourceRow[selected="true"] { background: %7; border-color: %7; }
        QFrame#codexSelectionPreview { background: %2; border: 1px solid %3; border-radius: 8px; }
        QPlainTextEdit#codexSelectionText { color: %4; background: transparent; border: 0; }
        QLabel#codexPreviewNote { font-size: 11px; }
        QPushButton#codexAttachment { text-align: left; font-size: 12px; color: %4; padding: 0 6px; }
        QToolButton#codexNewChat, QToolButton#codexHistoryMenu, QPushButton#codexAttachment,
        QToolButton#codexAttachmentClear, QToolButton#codexModelButton, QToolButton#codexCollapseComposer,
        QToolButton#codexDisplayMenu {
            background: transparent; border: 1px solid transparent; border-radius: 7px;
        }
        QToolButton#codexNewChat:hover, QToolButton#codexHistoryMenu:hover, QToolButton#codexAttachmentClear:hover,
        QToolButton#codexModelButton:hover, QToolButton#codexCollapseComposer:hover, QToolButton#codexDisplayMenu:hover {
            background: %2;
        }
        QPushButton#codexAttachment:hover { border-color: %3; }
        QToolButton#codexNewChat:focus, QToolButton#codexHistoryMenu:focus, QPushButton#codexAttachment:focus,
        QToolButton#codexAttachmentClear:focus, QToolButton#codexSendButton:focus,
        QToolButton#codexCopyReply:focus, QToolButton#codexJumpLatest:focus,
        QToolButton#codexModelButton:focus, QToolButton#codexCollapseComposer:focus,
        QToolButton#codexDisplayMenu:focus, QToolButton#codexImageRemove:focus,
        QPushButton#codexOlderButton:focus, QPushButton#codexReviewSuggestion:focus {
            border-color: %6;
        }
        QToolButton#codexSendButton { background: %6; border: 1px solid transparent; border-radius: 16px; }
        QToolButton#codexSendButton:disabled { background: %2; }
        QToolButton#codexSendButton:focus { border-color: %4; }
        QToolButton#codexModelButton { color: %4; font-size: 12px; padding: 0 2px; }
        QToolButton#codexModelButton:disabled { color: %5; }
        QFrame#codexModelPicker { color: %4; background: %1; border: 1px solid %3; border-radius: 9px; }
        QLabel#codexPickerEffort { color: %6; font-size: 18px; font-weight: 600; }
        QLabel#codexPickerNote, QSlider#codexPickerSlider { color: %5; font-size: 12px; }
        QPushButton#codexPickerModel, QPushButton#codexPickerSpeed, QToolButton#codexPickerReset {
            background: %1; color: %4; border: 1px solid %3; border-radius: 6px; padding: 5px 8px;
        }
        QPushButton#codexPickerModel { text-align: left; }
        QPushButton#codexPickerSpeed { color: %6; background: %2; font-size: 12px; }
        QToolButton#codexPickerReset { border-color: transparent; padding: 2px; }
        QPushButton#codexPickerModel:hover, QPushButton#codexPickerSpeed:hover, QToolButton#codexPickerReset:hover {
            background: %7;
        }
        QPushButton#codexPickerModel:focus, QPushButton#codexPickerSpeed:focus, QToolButton#codexPickerReset:focus {
            border-color: %6;
        }
        QPushButton#codexPickerSpeed:disabled { color: %5; }
        QListWidget#codexPickerList { color: %4; background: %1; border: 1px solid %3; border-radius: 6px; }
        QListWidget#codexPickerList::item { padding: 6px 8px; }
        QListWidget#codexPickerList::item:selected { color: %4; background: %7; }
        QToolButton#codexDisplayMenu { color: %5; font-size: 13px; font-weight: 600; }
        QToolButton#codexQueueMenu {
            color: %4; font-size: 12px; padding: 3px 7px; border: 1px solid %3;
            border-radius: 7px; background: %1;
        }
        QToolButton#codexQueueMenu:hover, QToolButton#codexQueueMenu:focus { border-color: %6; }
        QFrame#codexImageTile { background: %2; border: 1px solid %3; border-radius: 6px; }
        QToolButton#codexImageRemove {
            color: %4; background: %1; border: 1px solid %3; border-radius: 7px; font-size: 12px;
        }
        QToolButton#codexImageRemove:hover, QToolButton#codexImageRemove:focus { border-color: %6; }
        QToolButton#codexImagePreview { background: transparent; border: 1px solid transparent; }
        QToolButton#codexImagePreview:focus { border-color: %6; }
        QFrame#codexEditReceipt { border-top: 1px solid %3; }
        QLabel#codexEditOutcome { font-weight: 600; font-size: 12px; }
        QLabel#codexEditLocation { color: %5; font-size: 12px; }
        QLabel#codexEditProblem { font-size: 12px; color: %5; }
        QLabel#codexEditOutcome[problem="true"], QLabel#codexEditProblem[problem="true"] { color: %8; }
        QLabel#codexDiffTitle { font-size: 15px; font-weight: 600; }
        QTextBrowser#codexDiffView { background: %1; color: %4; border: 0; }
        QToolButton#codexEditAction, QPushButton#codexRetryEdit {
            color: %6; background: transparent; border: 1px solid transparent;
            border-radius: 5px; font-size: 12px; padding: 3px 4px;
        }
        QToolButton#codexEditAction:hover, QPushButton#codexRetryEdit:hover { background: %2; }
        QToolButton#codexEditAction:focus, QPushButton#codexRetryEdit:focus { border-color: %6; }
        QPushButton#codexThreadTitle {
            color: %4; background: transparent; border: 1px solid transparent;
            border-radius: 8px; padding: 3px 4px; font-weight: 600; text-align: left;
        }
        QPushButton#codexThreadTitle:hover { background: %2; }
        QPushButton#codexThreadTitle:focus { border-color: %6; }
        QPushButton#codexOlderButton, QPushButton#codexReviewSuggestion {
            color: %5; background: transparent; border: 1px solid %3;
            border-radius: 7px; padding: 4px 10px; font-size: 12px;
        }
        QPushButton#codexOlderButton:hover, QPushButton#codexReviewSuggestion:hover { background: %2; }
        QToolButton#codexCopyReply {
            background: transparent; border: 1px solid transparent; border-radius: 6px;
        }
        QToolButton#codexJumpLatest {
            color: %4; background: %1; border: 1px solid %3; border-radius: 13px; padding: 0 9px; font-size: 12px;
        }
        QToolButton#codexCopyReply:hover, QToolButton#codexJumpLatest:hover { background: %2; }
    )css").arg(canvas, surface, rule, ink, muted, accent, selection, error, userBubble);
}

enum class SidebarGlyph {
    Plus, Chevron, File, Selection, Remove, Send, Stop, Copy, Check, Down, FoldInput, UnfoldInput, Bolt, Reset, Back, OpenExternal
};

static QPixmap drawSidebarGlyph(SidebarGlyph glyph, QColor color) {
    QPixmap pixmap(40, 40);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(2);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    switch (glyph) {
    case SidebarGlyph::OpenExternal:
        painter.drawLine(QPointF(5,15),QPointF(15,5));
        painter.drawPolyline(QPolygonF({{7,5},{15,5},{15,13}}));
        break;
    case SidebarGlyph::Plus:
        painter.drawLine(QPointF(5, 10), QPointF(15, 10));
        painter.drawLine(QPointF(10, 5), QPointF(10, 15));
        break;
    case SidebarGlyph::Chevron:
        painter.drawPolyline(QPolygonF({{5.5,8},{10,12.5},{14.5,8}}));
        break;
    case SidebarGlyph::File:
        painter.drawRoundedRect(QRectF(5, 3.5, 10, 13), 1.8, 1.8);
        painter.drawLine(QPointF(7.5, 8), QPointF(12.5, 8));
        painter.drawLine(QPointF(7.5, 11.5), QPointF(12.5, 11.5));
        break;
    case SidebarGlyph::Selection:
        painter.drawLine(QPointF(5, 5), QPointF(5, 15));
        painter.drawLine(QPointF(15, 5), QPointF(15, 15));
        painter.drawLine(QPointF(8, 8), QPointF(12, 8));
        painter.drawLine(QPointF(8, 12), QPointF(12, 12));
        break;
    case SidebarGlyph::Remove:
        painter.drawLine(QPointF(6.5, 6.5), QPointF(13.5, 13.5));
        painter.drawLine(QPointF(13.5, 6.5), QPointF(6.5, 13.5));
        break;
    case SidebarGlyph::Send:
        painter.drawLine(QPointF(10, 15), QPointF(10, 5));
        painter.drawLine(QPointF(6, 9), QPointF(10, 5));
        painter.drawLine(QPointF(14, 9), QPointF(10, 5));
        break;
    case SidebarGlyph::Stop:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(6, 6, 8, 8), 1.4, 1.4);
        break;
    case SidebarGlyph::Copy:
        painter.drawRoundedRect(QRectF(7, 7, 9, 9), 1.5, 1.5);
        painter.drawPolyline(QPolygonF({{13,4},{5.5,4},{4,5.5},{4,13}}));
        break;
    case SidebarGlyph::Check:
        painter.drawPolyline(QPolygonF({{4.5,10},{8.5,14},{15.5,6}}));
        break;
    case SidebarGlyph::Down:
        painter.drawLine(QPointF(10, 5), QPointF(10, 15));
        painter.drawPolyline(QPolygonF({{6,11},{10,15},{14,11}}));
        break;
    case SidebarGlyph::Bolt:
        painter.drawPolyline(QPolygonF({{11,3.5},{5.5,10.5},{10,10.5},{9,16.5},{14.5,9},{10,9},{11,3.5}}));
        break;
    case SidebarGlyph::Reset:
        painter.drawArc(QRectF(4.5,4.5,11,11),145*16,-286*16);
        painter.drawPolyline(QPolygonF({{4.5,4.5},{4.5,8.5},{8.5,8.5}}));
        break;
    case SidebarGlyph::Back:
        painter.drawLine(QPointF(5,10),QPointF(15,10));
        painter.drawPolyline(QPolygonF({{9,6},{5,10},{9,14}}));
        break;
    case SidebarGlyph::FoldInput:
    case SidebarGlyph::UnfoldInput:
        painter.drawLine(QPointF(4.5, 14.5), QPointF(15.5, 14.5));
        if(glyph==SidebarGlyph::FoldInput)painter.drawPolyline(QPolygonF({{6,6.5},{10,10.5},{14,6.5}}));
        else painter.drawPolyline(QPolygonF({{6,10.5},{10,6.5},{14,10.5}}));
        break;
    }
    return pixmap;
}

static QIcon sidebarGlyph(SidebarGlyph glyph, QColor color, QColor disabled = {}) {
    QIcon result(drawSidebarGlyph(glyph, color));
    if (disabled.isValid()) result.addPixmap(drawSidebarGlyph(glyph, disabled), QIcon::Disabled);
    return result;
}

static void styleState(QWidget *widget, const char *name, bool value) {
    if (widget->property(name).isValid() && widget->property(name).toBool() == value) return;
    widget->setProperty(name, value);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

constexpr int toolbarIconSize = 26;

static QRect centeredSquare(const QImage &image) {
    const int side = qMin(image.width(), image.height());
    return QRect((image.width()-side)/2, (image.height()-side)/2, side, side);
}

static QIcon circularToolbarIcon(const QImage &image) {
    QIcon icon;
    if (image.isNull()) return icon;
    // Average the artwork at each device size before clipping it to the toolbar disk.
    const QImage square = image.width()==image.height() ? image : image.copy(centeredSquare(image));
    for (int scale : {1, 2, 3}) {
        const int size = toolbarIconSize*scale;
        const QRect bounds(scale, scale, size-2*scale, size-2*scale);
        QImage mask(size,size,QImage::Format_ARGB32_Premultiplied);
        mask.fill(Qt::transparent);
        {
            QPainter painter(&mask);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(Qt::white);
            painter.drawEllipse(bounds);
        }
        QImage rendered(size,size,QImage::Format_ARGB32_Premultiplied);
        rendered.fill(Qt::transparent);
        {
            QPainter painter(&rendered);
            painter.drawImage(bounds.topLeft(),square.scaled(bounds.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
            painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            painter.drawImage(0,0,mask);
        }
        auto pixmap=QPixmap::fromImage(rendered);
        pixmap.setDevicePixelRatio(scale);
        icon.addPixmap(pixmap);
    }
    return icon;
}
