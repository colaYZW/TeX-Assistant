// The harness supplies F with paths in a new profile and synthetic text only.
registerAsBackgroundScript("tex-assistant-public-smoke");
var step = 0, tick = 0, settle = 0, report = {checks:[]};
var firstLaunch = !app.fileExists(F.firstResult);
var manyLaunch = app.fileExists(F.result);
var blankLaunch = app.fileExists(F.manyResult);
var restoreLaunch = app.fileExists(F.blankResult);
var historyLaunch = app.fileExists(F.restoreResult);
function ctl(op, data) {
    var action = app.getManagedAction("codexSidebarBridge/test");
    data = data || {};
    data.op = op;
    action.statusTip = JSON.stringify(data);
    action.trigger();
}
function check(label, ok) {
    if (!ok) throw Error(label);
    report.checks.push(label);
}
function text() {return String(editor.text()).replace(/\r\n/g, "\n");}
function disk() {return String(readFile(F.source)).replace(/\r\n/g, "\n");}
function ready(s, id) {return s.threadId === id && s.ready && !s.loadingHistory && !s.busy;}
function simulateAuthorEdit() {
    // Reuse this registered script. Triggering an extra anonymous macro for
    // each edit retains script engines and distorts long-run memory readings.
    if (app.getCurrentFileName() !== F.source || text().split("\n")[F.authorLine] !== F.authorBefore)
        throw Error("The simulated author's target changed");
    var edit = new QDocumentCursor(editor.document(), F.authorLine, 0);
    edit.select(F.authorLine, 0, F.authorLine, F.authorBefore.length);
    edit.replaceSelectedText(F.authorAfter);
    cursor = new QDocumentCursor(editor.document(), F.resultLine, 0);
}
function send(id) {
    ctl("draft", {text:F.threads[id].prompt});
    ctl("send");
}
function select(id) {ctl("select", {id:id, title:F.threads[id].title});}
function capture(name, panel) {ctl("capture", {path:F.images + "/" + name + ".png", panelOnly:panel});}
function finish() {
    var destination = F.result;
    if (firstLaunch) destination = F.firstResult;
    if (manyLaunch) destination = F.manyResult;
    if (blankLaunch) destination = F.blankResult;
    if (restoreLaunch) destination = F.restoreResult;
    if (historyLaunch) destination = F.historyResult;
    writeFile(destination, JSON.stringify(report));
    app.fileExit();
}
function ask(kind) {
    ctl("draft", {text:F.questions[kind].prompt});
    ctl("send");
}
function questionFlow(s) {
    if (step === 0 && s.attached) {
        ctl("toolbarClick");
        ctl("size", {width:1600, height:960, dockWidth:560});
        step = 1;
    } else if (step === 1 && ready(s,"alpha") && s.sourceScope === "document") {
        check("One toolbar click opens the chat directly", s.visible && s.messages === 2 && s.page === 0);
        check("No license dialog on startup", s.licenseVisible === false);
        ctl("licenseDialog");
        settle = tick + 5;
        step = 2;
    } else if (step === 2 && tick >= settle && s.licenseVisible) {
        check("The license dialog can be opened on demand", true);
        ctl("capture", {path:F.images + "/00-license.png", licenseOnly:true});
        ctl("licenseClose");
        step = 3;
    } else if (step === 3 && !s.licenseVisible && ready(s,"alpha")) {
        ask("paper");
        step = 4;
    } else if (step === 4 && s.busy && s.runStatus.endsWith("生成中")) {
        ctl("fixtureFinish");
        settle = tick + 10;
        step = 5;
    } else if (step === 5 && tick >= settle && ready(s,"alpha") && s.messages === 4) {
        check("An attached question returns only the ordinary answer",
              s.assistantText.indexOf(F.questions.paper.answer) >= 0 && !s.editReceipt && !s.diffCanApply);
        check("Discussion preserves the manuscript", text() === F.original && disk() === F.original);
        capture("00-question", true);
        ctl("detachSource");
        step = 6;
    } else if (step === 6 && !s.attachmentEnabled && ready(s,"alpha")) {
        ask("plain");
        step = 7;
    } else if (step === 7 && s.busy && s.runStatus.endsWith("生成中")) {
        check("Detached question has no edit binding", !s.editorEditInFlight);
        ctl("fixtureFinish");
        settle = tick + 10;
        step = 8;
    } else if (step === 8 && tick >= settle && ready(s,"alpha") && s.messages === 6) {
        check("Detached question returns an answer without modifying the manuscript",
              s.assistantText.indexOf(F.questions.plain.answer) >= 0 && !s.editReceipt &&
              text() === F.original && disk() === F.original);
        ctl("attachSource");
        step = 9;
    } else if (step === 9 && s.attachmentEnabled && s.sourceScope === "document") {
        ctl("toolbarClick");
        step = 10;
    } else if (step === 10 && !s.visible) {
        report.passed = true;
        finish();
        return;
    }
    setTimeout(poll,80);
}
function tabIndex(s,id) {
    var position = s.tabIds.indexOf(id);
    if (position < 0) throw Error("Missing tab " + id);
    return position;
}
function activate(s,id) {ctl("activateTab",{index:tabIndex(s,id)});}
function showing(s,id) {return s.threadId === id && s.tabIds[s.activeTab] === id;}
function loaded(s,id) {return showing(s,id) && ready(s,id) && s.sourceScope === "document";}
function generating(s,id) {return showing(s,id) && s.busy && s.runStatus.endsWith("生成中");}
function memo(id) {return "草稿 · " + F.threads[id].title;}
function remember(id) {ctl("draft",{text:memo(id)});}
function blankFlow(s) {
    if (step === 0 && s.attached) {
        ctl("toolbarClick");
        ctl("size",{width:1600,height:960,dockWidth:560});
        step = restoreLaunch ? 30 : 1;
    } else if (step === 1 && loaded(s,"alpha")) {
        ctl("newTab");
        step = 2;
    } else if (step === 2 && loaded(s,"") && s.tabCount === 2) {
        check("First empty tab is independent", s.activeTab === 1 && !s.draft);
        ctl("draft",{text:F.questions.paper.prompt});
        ctl("newTab");
        step = 3;
    } else if (step === 3 && loaded(s,"") && s.tabCount === 3) {
        check("Second empty tab has its own draft", s.activeTab === 2 && !s.draft);
        ctl("draft",{text:F.secondDraft});
        ctl("activateTab",{index:1});
        step = 4;
    } else if (step === 4 && loaded(s,"") && s.activeTab === 1) {
        check("Returning to the first empty tab restores its question", s.draft === F.questions.paper.prompt);
        ctl("send");
        step = 5;
    } else if (step === 5 && app.fileExists(F.preID) && s.busy) {
        check("First message is pending without a conversation ID", !s.threadId && !s.draft);
        ctl("draft",{text:F.draft});
        ctl("activateTab",{index:2});
        step = 6;
    } else if (step === 6 && loaded(s,"") && s.activeTab === 2) {
        check("Switching before acknowledgement keeps the other draft",
              s.draft === F.secondDraft && !s.tabIds[1] && s.activeTaskCount === 1);
        writeFile(F.lateID,"acknowledge");
        step = 7;
    } else if (step === 7 && s.tabIds[1] === "fresh" && s.activeTaskCount === 0) {
        check("A delayed ID binds only its original tab",
              s.tabCount === 3 && s.activeTab === 2 && !s.threadId && !s.tabIds[2] && s.draft === F.secondDraft);
        ctl("activateTab",{index:1});
        step = 8;
    } else if (step === 8 && loaded(s,"fresh") && s.messages === 2) {
        check("Assigned chat keeps its answer and next draft",
              s.draft === F.draft && s.assistantText.indexOf(F.questions.paper.answer) >= 0);
        ctl("activateTab",{index:2});
        step = 9;
    } else if (step === 9 && loaded(s,"") && s.activeTab === 2 && s.draft === F.secondDraft) {
        ctl("toolbarClick");
        step = 10;
    } else if (step === 30 && s.ready && s.visible && !s.loadingHistory) {
        check("Restart restores the active blank slot and all three tabs",
              s.tabCount === 3 && s.tabIds[0] === "alpha" && s.tabIds[1] === "fresh" &&
              s.activeTab === 2 && !s.threadId && s.draft === F.secondDraft);
        ctl("activateTab",{index:1});
        step = 31;
    } else if (step === 31 && loaded(s,"fresh") && s.messages === 2) {
        check("Restart restores the assigned chat without a duplicate submission",
              s.draft === F.draft && s.assistantText.indexOf(F.questions.paper.answer) >= 0);
        ctl("toolbarClick");
        step = 10;
    } else if (step === 10 && !s.visible) {
        report.passed = true;
        finish();
        return;
    }
    setTimeout(poll,80);
}
function multiFlow(s,receipt,build) {
    if (step === 0 && s.attached) {
        check("Parallel session loaded the release", s.sidebarVersion === F.version && text() === F.original);
        ctl("toolbarClick");
        ctl("size",{width:1640,height:960,dockWidth:660});
        step = 1;
    } else if (step === 1 && loaded(s,"alpha")) {
        check("Start with a single saved conversation", s.tabCount === 1);
        editor.scrollToFirstLine(25);
        remember("alpha");
        ctl("newTab");
        step = 2;
    } else if (step === 2 && s.tabCount === 2 && !s.threadId) {
        check("New blank tab has an empty draft", s.draft === "");
        select("beta");
        step = 3;
    } else if (step === 3 && loaded(s,"beta")) {
        check("A history item reuses the empty tab", s.tabCount === 2 && !s.draft);
        remember("beta");
        select("gamma");
        step = 4;
    } else if (step === 4 && loaded(s,"gamma")) {
        remember("gamma");
        ctl("newTab");
        step = 5;
    } else if (step === 5 && loaded(s,"")) {
        check("Fourth task starts in a blank tab without a thread ID", s.tabCount === 4 && !s.draft);
        remember("delta");
        select("epsilon");
        step = 6;
    } else if (step === 6 && loaded(s,"epsilon")) {
        check("Five independent tabs are open", s.tabCount === 5 && s.tabIds.length === 5 && !s.draft);
        remember("epsilon");
        ctl("closeTab",{index:tabIndex(s,"epsilon")});
        step = 7;
    } else if (step === 7 && s.tabCount === 4 && !s.loadingHistory) {
        check("Closing the current tab leaves its neighbors open", s.tabIds.indexOf("epsilon") === -1);
        ctl("reopenTab");
        step = 8;
    } else if (step === 8 && loaded(s,"epsilon")) {
        check("Reopening restores both the chat and draft", s.tabCount === 5 && s.draft === memo("epsilon"));
        settle = tick + 6;
        step = 9;
    } else if (step === 9 && tick >= settle) {
        check("Wide view fits all five tab headers", s.tabBarFits && s.visibleTabCount === 5);
        capture("07-tabs",true);
        ctl("size",{width:1340,height:860,dockWidth:320});
        settle = tick + 7;
        step = 10;
    } else if (step === 10 && tick >= settle) {
        capture("08-narrow",true);
        step = 101;
    } else if (step === 101) {
        check("Narrow view uses overflow without losing a tab",
              s.tabBarFits && s.visibleTabCount > 0 && s.visibleTabCount < s.tabCount && s.tabCount === 5);
        ctl("size",{width:1640,height:960,dockWidth:660});
        activate(s,"alpha");
        step = 11;
    } else if (step === 11 && loaded(s,"alpha")) {
        check("Switching back restores the first draft", s.draft === memo("alpha"));
        send("alpha");
        step = 12;
    } else if (step === 12 && generating(s,"alpha")) {
        select("beta");
        step = 13;
    } else if (step === 13 && loaded(s,"beta")) {
        check("Choosing an open chat focuses its existing tab", s.tabCount === 5 && s.draft === memo("beta"));
        send("beta");
        step = 14;
    } else if (step === 14 && generating(s,"beta")) {
        activate(s,"gamma");
        step = 15;
    } else if (step === 15 && loaded(s,"gamma")) {
        check("The third draft is independent", s.draft === memo("gamma"));
        send("gamma");
        step = 16;
    } else if (step === 16 && generating(s,"gamma") && s.activeTaskCount === 3) {
        check("Three chats run at once", s.waitingTaskCount === 0);
        settle = tick + 7;
        step = 17;
    } else if (step === 17 && tick >= settle) {
        capture("09-running",true);
        activate(s,"");
        step = 18;
    } else if (step === 18 && loaded(s,"")) {
        check("A fourth chat can be opened while three run", s.draft === memo("delta"));
        send("delta");
        step = 19;
    } else if (step === 19 && s.waitingTaskCount === 1) {
        check("The fourth request waits without reaching the backend", s.activeTaskCount === 3 &&
              !app.fileExists(F.started));
        settle = tick + 7;
        step = 20;
    } else if (step === 20 && tick >= settle) {
        capture("10-waiting",true);
        capture("10-editor",false);
        step = 200;
    } else if (step === 200) {
        check("The waiting message appears once in the empty chat", s.waitingMessageVisible && s.messages === 1);
        ctl("draft",{text:F.draft});
        ctl("cancelWaiting");
        step = 201;
    } else if (step === 201 && s.waitingTaskCount === 0) {
        check("Retrieving a request removes its waiting bubble", s.waitingMessageVisible === false && s.messages === 0);
        check("Taking back a waiting task preserves both the new draft and unsent request",
              s.draft.indexOf(F.draft) >= 0 && s.draft.indexOf(F.threads.delta.prompt) >= 0 &&
              s.activeTaskCount === 3 && !app.fileExists(F.started));
        send("delta");
        step = 202;
    } else if (step === 202 && s.waitingTaskCount === 1) {
        check("Resubmission waits for one slot", s.activeTaskCount === 3 && !app.fileExists(F.started));
        ctl("draft",{text:F.draft});
        activate(s,"beta");
        step = 21;
    } else if (step === 21 && generating(s,"beta")) {
        check("No manual dequeue before a slot is free", s.waitingTaskCount === 1 && !app.fileExists(F.started));
        ctl("closeTab",{index:tabIndex(s,"alpha")});
        step = 211;
    } else if (step === 211 && s.tabCount === 4 && generating(s,"beta")) {
        check("Closing a running tab neither cancels it nor starts the queued task", s.activeTaskCount === 3 &&
              s.tabIds.indexOf("alpha") < 0 && s.waitingTaskCount === 1 && !app.fileExists(F.started));
        ctl("fixtureFinish");
        step = 22;
    } else if (step === 22 && app.fileExists(F.started) && s.activeTaskCount === 3 &&
               s.waitingTaskCount === 0 && disk() === F.betaOnly && !s.busy && s.tabIds.indexOf("delta") >= 0) {
        check("The fourth chat is created automatically in the background",
              showing(s,"beta") && text() === F.betaOnly && s.tabIds.indexOf("delta") >= 0 &&
              s.tabIds.indexOf("") === -1);
        simulateAuthorEdit();
        check("Author edits between asynchronous replies", text() === F.onlyB && disk() === F.betaOnly);
        settle = tick + 6;
        step = 23;
    } else if (step === 23 && tick >= settle) {
        capture("11-resumed",true);
        writeFile(F.release,"complete");
        step = 24;
    } else if (step === 24 && s.activeTaskCount === 0 && !s.waitingTaskCount &&
               text() === F.many && disk() === F.many) {
        check("Unrelated edits apply and save while the second chat remains selected", showing(s,"beta"));
        activate(s,"gamma");
        step = 25;
    } else if (step === 25 && loaded(s,"gamma") && receipt.state === "failed") {
        check("Only the overlapping request fails", text() === F.many && disk() === F.many && !!receipt.detail);
        settle = tick + 6;
        step = 26;
    } else if (step === 26 && tick >= settle) {
        capture("12-conflict",true);
        ctl("reopenTab");
        step = 27;
    } else if (step === 27 && loaded(s,"alpha") && receipt.state === "saved" &&
               build.state === "success" && receipt.canUndo) {
        check("Reopening a formerly running tab shows its saved edit", receipt.canUndo && s.tabCount === 5);
        activate(s,"delta");
        step = 28;
    } else if (step === 28 && loaded(s,"delta") && receipt.state === "saved" &&
               build.state === "success" && receipt.canUndo) {
        check("Only the delivered question and answer remain after dispatch",
              s.waitingMessageVisible === false && s.messages === 2);
        check("The queued edit has its own successful build", build.pdf === F.pdf && receipt.canUndo);
        check("The new draft survived background dispatch", s.draft === F.draft);
        settle = tick + 5;
        step = 29;
    } else if (step === 29 && tick >= settle) {
        capture("13-saved",true);
        ctl("editUndo");
        step = 30;
    } else if (step === 30 && receipt.state === "reverted") {
        check("Undo of the queued edit keeps both other edits and the author change", text() === F.merged);
        editor.undo();
        check("Undo of the rollback is a single action", text() === F.many);
        editor.undo(); editor.undo();
        check("Two background commits undo independently", text() === F.onlyB);
        editor.undo();
        check("Author edit retained its own undo", text() === F.betaOnly);
        editor.undo(); editor.save();
        check("No hidden or duplicate edit was applied", text() === F.original && disk() === F.original);
        report.passed = true;
        finish();
        return;
    }
    if (build.state === "failed" || build.state === "unverified") throw Error("Parallel build failed");
    setTimeout(poll,80);
}
function pagedHistory(s) {
    var counts = [24,48,72,80,86];
    if (step === 0 && s.attached) {
        if (!s.visible) ctl("toolbarClick");
        step = 1;
    } else if (step <= 5 && step > 0 && loaded(s,"alpha") && s.messages === counts[step-1]) {
        var keys = [];
        for (var n=44-s.messages/2; n<=43; ++n) keys.push(n+"/q",n+"/a");
        check("Chronological reload through "+s.messages+" messages",
              s.messageIds.join("|")===keys.join("|") && s.hasOlder===(step!==5));
        if (step === 1) check("Offscreen turns and progress are not rendered",
                             s.bufferedMessages===57 && s.activityCount===0);
        if (step === 4) check("Compressed turn and progress restored together",
                             s.activityCount===1 && s.bufferedMessages===0);
        if (step < 5) ctl("older");
        else settle = Date.now();
        step++;
    } else if (step === 6) {
        // No pause long enough to trigger the normal 750 ms idle save.
        ctl("draft",{text:s.draft+"x"});
        if (Date.now()-settle > 2600) {
            check("A checkpoint was persisted before typing stopped",
                  String(readFile(F.historyIni)).indexOf("=xxx") >= 0);
            ctl("reloadHistory");
            step = 7;
        }
    } else if (step === 7 && loaded(s,"alpha") && s.messages===24) {
        check("Reload releases expanded history without replacing the draft",
              s.hasOlder && s.activityCount===0 && s.draft.length>5 && s.bufferedMessages===57);
        report.passed=true;finish();return;
    }
    setTimeout(poll,110);
}
function poll() {
    var s = {};
    try {s = JSON.parse(readFile(F.diag));} catch (_) {}
    var receipt = s.editReceipt || {}, build = receipt.build || {};
    try {
        if (++tick > 650) throw Error("Timed out");
        if (historyLaunch) {
            pagedHistory(s);
            return;
        }
        if (firstLaunch) {
            questionFlow(s);
            return;
        }
        if (blankLaunch) {
            blankFlow(s);
            return;
        }
        if (manyLaunch) {
            multiFlow(s,receipt,build);
            return;
        }
        if (step === 0 && s.attached) {
            report.version = s.sidebarVersion;
            check("Loaded the requested release DLL", report.version === F.version);
            check("Native right-side dock", s.rightDock && !s.floating);
            check("Only the synthetic document is active", app.getCurrentFileName() === F.source);
            ctl("toolbarClick");
            ctl("size", {width:1600, height:960, dockWidth:560});
            step = 1;
        } else if (step === 1 && ready(s,"alpha") && s.sourceScope === "document" && s.messages === 2) {
            check("Restored the sample conversation", s.visible && text() === F.original && disk() === F.original);
            editor.scrollToFirstLine(25);
            ctl("draft",{text:F.threads.alpha.prompt});
            settle = tick + 8;
            step = 2;
        } else if (step === 2 && tick >= settle) {
            capture("01-before", true);
            capture("01-start", false);
            ctl("send");
            step = 3;
        } else if (step === 3 && s.busy && s.runStatus.endsWith("生成中")) {
            select("beta");
            step = 4;
        } else if (step === 4 && ready(s,"beta") && s.sourceScope === "document") {
            check("First chat continues in the background", s.backgroundCount === 1);
            send("beta");
            step = 5;
        } else if (step === 5 && s.busy && s.runStatus.endsWith("生成中")) {
            check("Two active edits on the same document", s.backgroundCount === 1);
            simulateAuthorEdit();
            check("Author's manual change during both replies", text() === F.waiting && disk() === F.original);
            ctl("draft",{text:F.draft});
            settle = tick + 6;
            step = 6;
        } else if (step === 6 && tick >= settle) {
            capture("02-parallel", true);
            capture("02-started", false);
            ctl("fixtureFinish");
            step = 7;
        } else if (step === 7 && !s.busy && !s.backgroundCount && build.state === "success") {
            check("Saved both edits and the author's independent change", text() === F.merged && disk() === F.merged);
            check("PDF attributed to the right source", receipt.state === "saved" &&
                build.root === F.source && build.pdf === F.pdf && app.fileExists(F.pdf));
            check("Next draft survived completion", s.draft === F.draft);
            settle = tick + 6;
            step = 8;
        } else if (step === 8 && tick >= settle) {
            capture("03-built", true);
            select("alpha");
            step = 9;
        } else if (step === 9 && ready(s,"alpha") && build.state === "success") {
            check("Background edit has the same PDF receipt", build.pdf === F.pdf && receipt.state === "saved");
            check("Draft does not leak to the first chat", s.draft === "");
            editor.scrollToFirstLine(27);
            settle = tick + 8;
            step = 10;
        } else if (step === 10 && tick >= settle) {
            capture("04-chat", true);
            capture("05-editor", false);
            ctl("editDiff");
            step = 11;
        } else if (step === 11 && s.page === 1) {
            check("The diff is available after the edit", s.diffHunks > 0);
            settle = tick + 5;
            step = 12;
        } else if (step === 12 && tick >= settle) {
            capture("06-diff", true);
            ctl("back");
            step = 13;
        } else if (step === 13 && s.page === 0) {
            ctl("editUndo");
            step = 14;
        } else if (step === 14 && receipt.state === "reverted") {
            check("Undo first chat only", text() === F.onlyB && disk() === F.merged);
            select("beta");
            step = 15;
        } else if (step === 15 && ready(s,"beta") && receipt.canUndo) {
            check("Restored the other draft", s.draft === F.draft);
            ctl("editUndo");
            step = 16;
        } else if (step === 16 && receipt.state === "reverted") {
            check("Undo second chat keeps the author's edit", text() === F.waiting);
            editor.undo();
            check("Undo second rollback in one step", text() === F.onlyB);
            editor.undo();
            check("Undo first rollback in one step", text() === F.merged);
            editor.undo(); editor.undo();
            check("One native undo per accepted edit", text() === F.waiting);
            editor.undo(); editor.save();
            check("Manual change has a separate undo", text() === F.original && disk() === F.original);
            ctl("toolbarClick");
            step = 17;
        } else if (step === 17 && !s.visible) {
            check("Toolbar closes the dock", true);
            report.passed = true;
            finish();
            return;
        }
        if (build.state === "failed" || build.state === "unverified") throw Error("Compilation failed");
    } catch (e) {
        report.error = String(e);
        report.step = step;
        if (manyLaunch) report.tabs = [s.tabIds,s.activeTab,s.activeTaskCount,s.waitingTaskCount,s.draft];
        report.detail = [s.threadId, s.runStatus, s.sourceScope, s.busy, s.messages, s.page, s.lastError, receipt, text()];
        if (app.getCurrentFileName() === F.source && text() !== F.original) {
            editor.setText(F.original);
            editor.save();
        }
        finish();
        return;
    }
    setTimeout(poll, 80);
}
setTimeout(poll, 80);
