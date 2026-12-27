// A local edit grant belongs to one submitted snapshot. Only the send receipt
// (or a client-ID-matched delivery lookup) may bind it to a Codex turn.
struct EditOrigin {
    QString thread,turn,client,document;
    QByteArray snapshotHash;
    QSet<QString> seen,retired;
    QString finalItem,finalText;
    QJsonObject projectPolicy;
    QByteArray finalHash;
    bool confirmed=false,ambiguous=false,cancelledByUser=false;

    static QByteArray hash(const QJsonObject &snapshot){
        return QCryptographicHash::hash(QJsonDocument(snapshot).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256);
    }
    static QString retryDigest(const QJsonObject &snapshot){
        // A cursor move alone does not invalidate a whole-document retry.
        QJsonObject source{{"file",snapshot.value("file")},{"scope",snapshot.value("scope")},
                           {"text",snapshot.value("text")}};
        if(snapshot.value("scope")=="selection"){
            source.insert("range",snapshot.value("range"));
            source.insert("document",snapshot.value("document"));
        }
        return QString::fromLatin1(hash(source).toHex());
    }
    void begin(const QString &id,const QString &clientId,const QString &file,const QJsonObject &snapshot){
        *this={};
        thread=id;
        client=clientId;
        document=file;
        snapshotHash=hash(snapshot);
    }
    bool confirm(const QString &id,const QString &turnId,const QString &clientId){
        if(id.isEmpty() || turnId.isEmpty() || clientId.isEmpty() || client!=clientId ||
           (!thread.isEmpty() && thread!=id) || (!turn.isEmpty() && turn!=turnId))return false;
        thread=id;
        turn=turnId;
        confirmed=true;
        return true;
    }
    void supersede(){
        projectPolicy={};
        retired.unite(seen);
        finalItem.clear();
        finalText.clear();
        finalHash.clear();
        ambiguous=false;
    }
    void setProjectPolicy(const QJsonObject &policy){
        projectPolicy=policy;
        // "只生成图片，不要修改正文" can authorize an auxiliary file
        // while prohibiting any patch to the editor.
        if(policy.value("filesOnly").toBool())cancelledByUser=false;
    }
    QString projectProblem(const QJsonObject &plan)const{
        if(projectPolicy.value("filesOnly").toBool() && !plan.value("edits").toArray().isEmpty())
            return "你要求保留正文，本轮方案包含正文修改。未写入任何文件。";
        if(!projectPolicy.value("targets").toArray().isEmpty() && plan.value("files").toArray().isEmpty() &&
           !plan.value("edits").toArray().isEmpty() && plan.value("action")=="apply")
            return "回复缺少指定的项目文件方案，已保留正文，避免插入失效引用。请基于最新文稿重试。";
        return {};
    }
    static bool cancelsEdit(const QString &text){
        // Restrict this safeguard to stand-alone cancellations, not exclusions
        // of one location such as “不要改第一段，改第二段”.
        static const QRegularExpression cancel(
            R"((?:^|[，。！？,;；\n])\s*(?:请|这次|本轮|现在)?\s*(?:(?:先别|先不要|暂时不要|暂不|先不|不要|不用|别|无需)(?:直接)?(?:修改|改动|改稿|改|写入)(?:原稿|文件|文稿|正文|稿件|文章|原文|任何内容|了)?|取消(?:刚才的|本轮的|这次的)?(?:修改|改稿)|只(?:解释|讨论|分析|回答)(?:原因|问题|一下)?|(?:do not|don't)\s+(?:edit|modify)(?:\s+the\s+(?:file|document))?)(?=\s*(?:$|[，。！？,;；!?.\n])))",
            QRegularExpression::CaseInsensitiveOption);
        return cancel.match(text).hasMatch();
    }
    void observe(const QString &id,const QString &turnId,const QString &item,const QString &phase,
                 const QString &text,bool final){
        if(client.isEmpty() || thread!=id || turnId.isEmpty() || (!turn.isEmpty() && turn!=turnId) ||
           item.isEmpty() || phase=="commentary" || phase=="partial_answer")return;
        seen.insert(item);
        if(!final || retired.contains(item) || (phase!="final_answer" && !phase.isEmpty()))return;
        if(editBlockOffset(text)<0)return;
        const auto digest=QCryptographicHash::hash(text.toUtf8(),QCryptographicHash::Sha256);
        if(!finalItem.isEmpty() && (finalItem!=item || finalHash!=digest))ambiguous=true;
        finalItem=item;
        finalText=text;
        finalHash=digest;
    }
    // A general history refresh is never an edit grant. Only reconcile the
    // exact delivery lookup, and discard items before the latest user input.
    bool recover(const QString &id,const QString &turnId,const QString &clientId,const QJsonArray &entries){
        if(!confirm(id,turnId,clientId))return false;
        bool matched=false;
        for(const auto &value:entries){
            const auto entry=value.toObject();
            if(entry.value("turnId")!=turnId)continue;
            if(entry.value("role")=="user"){
                matched=entry.value("clientMessageId")==clientId;
                finalItem.clear();finalText.clear();finalHash.clear();ambiguous=false;
            }else if(matched && entry.value("role")=="assistant"){
                observe(id,turnId,entry.value("id").toString(),entry.value("phase").toString(),
                        entry.value("text").toString(),true);
            }
        }
        return matched && !finalItem.isEmpty();
    }
    bool matchesText(const QString &id,const QString &turnId,const QString &clientId,const QString &file,
                     const QJsonObject &snapshot,const QString &text)const{
        return confirmed && thread==id && turn==turnId && client==clientId && document==file &&
               !file.isEmpty() && !finalItem.isEmpty() && !retired.contains(finalItem) &&
               QCryptographicHash::hash(text.toUtf8(),QCryptographicHash::Sha256)==finalHash &&
               hash(snapshot)==snapshotHash;
    }
    bool matches(const QString &id,const QString &turnId,const QString &clientId,const QString &file,
                 const QJsonObject &snapshot,const MessageWidget *message)const{
        return message && message->final && message->role=="assistant" && message->turnId==turnId &&
               (message->phase.isEmpty() || message->phase=="final_answer") &&
               matchesText(id,turnId,clientId,file,snapshot,message->text);
    }
};
