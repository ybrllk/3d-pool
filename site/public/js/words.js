// Everything the pages say, in both languages. After a change here: python3 fonts.py (needs the two full fonts, see there).
const WORDS = {
    en: {
        invite: ["You are", "invited to", "the playtest"],
        download: ["Download", "for Windows"], send: ["Send to", "my PC"], copied: ["Link", "copied"],
        protected: "Windows protected your PC", moreInfo: "More info", runAnyway: "Run anyway", dontRun: "Don't run", app: "App: Black Eight.exe",
        uncommon: "Black Eight.exe isn't commonly downloaded", keep: "Keep", remove: "Delete",
        blocked: "Suspicious download blocked", through: "Download suspicious file", forget: "Delete from history",
        addPicture: "Add a screenshot", dropPicture: "Remove the screenshot", ask: "How did it play?", email: "Email for your gift", emailHidden: "Email for your gift, never shown",
        name: "Name", post: "Post", player: "Player", open: "Open the picture", close: "Close", again: "Try again", language: "中文",
        text_error: "Write how it played first", email_error: "Check the email address", picture_error: "That is not a picture this page can read. Use a JPEG or PNG",
        big_error: "That picture is too big", hour_error: "Try again in an hour", day_error: "The wall is full for today. Try again tomorrow",
        paused_error: "Comments are paused for now", room_error: "No room for pictures now. Post it without one", offline_error: "No connection. Try again", again_error: "That did not work. Try again",
        password: "Password", enter: "Enter", password_error: "Wrong password", wait_error: "Try again in 15 minutes", pause: "Pause comments", nearlyFull: "Nearly full: comments come without pictures now",
        copyAll: "Copy all emails", save: "Save as a file", bin: "Delete", sure: "Delete for good?", sureTester: "Remove from the gift list?",
    },
    zh: {
        invite: ["诚邀你", "参加试玩"],
        download: ["下载", "Windows 版"], send: ["发送到", "我的电脑"], copied: ["链接", "已复制"],
        protected: "Windows 已保护你的电脑", moreInfo: "更多信息", runAnyway: "仍要运行", dontRun: "不运行", app: "应用: Black Eight.exe",
        uncommon: "通常不会下载 Black Eight.exe", keep: "保留", remove: "删除",
        blocked: "已阻止可疑下载操作", through: "下载可疑文件", forget: "从下载记录中删除",
        addPicture: "添加截图", dropPicture: "移除截图", ask: "玩得怎么样？", email: "留下邮箱领礼物", emailHidden: "留下邮箱领礼物，不会公开",
        name: "名字", post: "发布", player: "玩家", open: "查看图片", close: "关闭", again: "重试", language: "English",
        text_error: "先写下试玩感受", email_error: "请检查邮箱地址", picture_error: "无法读取这张图片，请使用 JPEG 或 PNG",
        big_error: "图片太大", hour_error: "请一小时后再试", day_error: "今天的留言已满，请明天再试",
        paused_error: "留言暂时关闭", room_error: "暂时无法添加图片，请只发文字", offline_error: "没有网络，请重试", again_error: "没有成功，请重试",
        password: "密码", enter: "进入", password_error: "密码错误", wait_error: "请15分钟后再试", pause: "暂停留言", nearlyFull: "空间快满了，新留言不能带图片",
        copyAll: "复制全部邮箱", save: "保存为文件", bin: "删除", sure: "确定永久删除？", sureTester: "确定从礼物名单中移除？",
    },
};

// A browser may refuse to remember anything; the page works without.
export const memory = {
    get: (key) => { try { return localStorage.getItem(key); } catch { return null; } },
    set: (key, value) => { try { localStorage.setItem(key, value); } catch {} },
};

let lang = memory.get("lang") ?? (/^zh/i.test(navigator.language) ? "zh" : "en");
if (!WORDS[lang]) lang = "en";
export const word = (key) => WORDS[lang][key];

/** An element that keeps its words when the language changes: `where` is its text, or an attribute. Lists become lines. */
export function say(element, key, where = "text") {
    (element.said ??= {})[where] = key;
    const words = word(key);
    if (where !== "text") element.setAttribute(where, words);
    else if (Array.isArray(words)) element.replaceChildren(...words.map((line) => Object.assign(document.createElement("span"), { textContent: line })));
    else element.textContent = words;
    element.setAttribute("data-said", "");
    return element;
}

export function setLanguage(next) {
    lang = next;
    memory.set("lang", next);
    show();
}
export function show(root = document) {
    document.documentElement.lang = lang === "zh" ? "zh-CN" : "en";
    for (const element of root.querySelectorAll("[data-word]")) { // In the page file: data-word="post placeholder:name"
        for (const one of element.dataset.word.split(" ")) {
            const [where, key] = one.includes(":") ? one.split(":") : ["text", one];
            say(element, key, where);
        }
        element.removeAttribute("data-word");
    }
    for (const element of root.querySelectorAll("[data-said]")) for (const [where, key] of Object.entries(element.said ?? {})) say(element, key, where);
}
export function languageButton(button) {
    button.addEventListener("click", () => setLanguage(lang === "zh" ? "en" : "zh"));
}
