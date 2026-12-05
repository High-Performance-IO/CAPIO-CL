// Highlights the YAML and JSON examples of the manual, and shows the two formats of an example
// as tabs. Doxygen's own highlighting classes are used, so that the colours follow its theme.
(function () {
    "use strict";

    const TOKENS = {
        yaml: new RegExp([
            /(?<comment>(?<=^|\s)#.*)/,
            /(?<key>(?:"(?:\\.|[^"\\])*"|[^\s\[\]{},"'#-][^\s\[\]{},:]*)(?=:(?:\s|$)))/,
            /(?<string>"(?:\\.|[^"\\])*"|'[^']*')/,
            /(?<reference>\$\{\w+\})/,
            /(?<value>(?<![\w.\/:*-])(?:true|false|null|-?\d+(?:\.\d+)?)(?![\w.\/:*-]))/
        ].map(part => part.source).join("|"), "g"),
        json: new RegExp([
            /(?<key>"(?:\\.|[^"\\])*"(?=\s*:))/,
            /(?<string>"(?:\\.|[^"\\])*")/,
            /(?<value>\b(?:true|false|null)\b|-?\b\d+(?:\.\d+)?\b)/
        ].map(part => part.source).join("|"), "g")
    };

    const CLASSES = {
        comment: "comment",
        key: "keyword",
        string: "stringliteral",
        reference: "preprocessor",
        value: "keywordflow"
    };

    function highlight(line, tokens) {
        const text = line.textContent;
        const content = document.createDocumentFragment();
        let end = 0;
        for (const match of text.matchAll(tokens)) {
            const kind = Object.keys(match.groups).find(name => match.groups[name] !== undefined);
            const span = document.createElement("span");
            span.className = CLASSES[kind];
            span.textContent = match[0];
            content.append(text.slice(end, match.index), span);
            end = match.index + match[0].length;
        }
        content.append(text.slice(end));
        line.replaceChildren(content);
    }

    function languageOf(element) {
        if (!element || !element.classList.contains("snippet")) {
            return null;
        }
        return element.classList.contains("snippet-json") ? "json" : "yaml";
    }

    function select(language) {
        document.querySelectorAll(".snippet-group").forEach(group => {
            group.querySelectorAll(".snippet-tabs button").forEach(button => {
                button.setAttribute("aria-pressed", String(button.dataset.language === language));
            });
            group.querySelectorAll(".snippet").forEach(snippet => {
                snippet.hidden = languageOf(snippet) !== language;
            });
        });
        try {
            localStorage.setItem("capiocl-format", language);
        } catch (error) {
            // storage may be unavailable for local files: the choice is then not remembered
        }
    }

    function group(first, second) {
        const container = document.createElement("div");
        const tabs = document.createElement("div");
        container.className = "snippet-group";
        tabs.className = "snippet-tabs";
        for (const snippet of [first, second]) {
            const button = document.createElement("button");
            button.type = "button";
            button.dataset.language = languageOf(snippet);
            button.textContent = button.dataset.language.toUpperCase();
            button.addEventListener("click", () => select(button.dataset.language));
            tabs.append(button);
        }
        first.before(container);
        container.append(tabs, first, second);
    }

    function run() {
        // Doxygen also leaves empty copies of the wrapper around each block: drop them
        document.querySelectorAll(".snippet:empty").forEach(element => element.remove());
        const snippets = Array.from(document.querySelectorAll(".snippet"));
        for (const snippet of snippets) {
            snippet.querySelectorAll(".fragment .line").forEach(
                line => highlight(line, TOKENS[languageOf(snippet)]));
        }
        for (const snippet of snippets) {
            const next = snippet.nextElementSibling;
            if (!snippet.closest(".snippet-group") && languageOf(next) &&
                languageOf(next) !== languageOf(snippet)) {
                group(snippet, next);
            }
        }
        let preferred = null;
        try {
            preferred = localStorage.getItem("capiocl-format");
        } catch (error) {
            // see select()
        }
        select(preferred === "json" ? "json" : "yaml");
    }

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", run);
    } else {
        run();
    }
}());
