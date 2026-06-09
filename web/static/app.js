"use strict";

const STAGES = [
    {
        title: "Start with source",
        icon: "{}",
        heading: "Characters are the compiler's raw material",
        body: "The compiler reads this text exactly as written. Line and column positions established here follow every token, tree node, and diagnostic through the pipeline.",
    },
    {
        title: "Lexical analysis",
        icon: "Aa",
        heading: "The lexer groups characters into tokens",
        body: "Whitespace and comments disappear. Keywords, identifiers, literals, operators, and punctuation become a precise stream that the parser can consume.",
    },
    {
        title: "Syntax analysis",
        icon: "⌘",
        heading: "The parser discovers grammatical structure",
        body: "Tokens become an abstract syntax tree. Expand nodes to follow how declarations, statements, and expressions nest according to precedence and grammar rules.",
    },
    {
        title: "Semantic analysis",
        icon: "✓",
        heading: "Names and types gain meaning",
        body: "Scopes are built, identifiers are resolved, expression types are inferred, and rules that grammar alone cannot express are checked.",
    },
    {
        title: "Code generation",
        icon: "01",
        heading: "Validated structure becomes native input",
        body: "The compiler emits portable C, isolates user identifiers, then asks GCC for real machine assembly. Compare the high-level and low-level forms.",
    },
    {
        title: "Program execution",
        icon: "▶",
        heading: "The generated program finally runs",
        body: "A successful executable is launched inside a two-second limit. Its output and exit status are the observable behavior produced by every earlier stage.",
    },
];

const state = {
    examples: [],
    activeStage: 0,
    result: null,
    tourTimer: null,
    codeMode: "c",
};

const elements = {};

document.addEventListener("DOMContentLoaded", async () => {
    cacheElements();
    bindEvents();
    renderEmptyViews();
    setStage(0);
    updateEditorStats();
    await loadExamples();
    await checkHealth();
    analyze();
});

function cacheElements() {
    [
        "source-editor",
        "line-numbers",
        "line-count",
        "character-count",
        "example-select",
        "example-note",
        "analyze-button",
        "tour-button",
        "previous-stage",
        "next-stage",
        "stage-title",
        "stage-counter",
        "stage-explainer",
        "loading-overlay",
        "loading-message",
        "toast",
        "connection-status",
        "source-view",
        "tokens-view",
        "ast-view",
        "semantics-view",
        "codegen-view",
        "execution-view",
    ].forEach((id) => {
        elements[id] = document.getElementById(id);
    });
}

function bindEvents() {
    elements["source-editor"].addEventListener("input", () => {
        updateEditorStats();
        markResultsStale();
    });
    elements["source-editor"].addEventListener("scroll", (event) => {
        elements["line-numbers"].scrollTop = event.target.scrollTop;
    });
    elements["source-editor"].addEventListener("keydown", (event) => {
        if (event.key === "Tab") {
            event.preventDefault();
            const editor = event.target;
            const start = editor.selectionStart;
            editor.setRangeText("    ", start, editor.selectionEnd, "end");
            updateEditorStats();
            markResultsStale();
        }
        if ((event.ctrlKey || event.metaKey) && event.key === "Enter") {
            event.preventDefault();
            analyze();
        }
    });
    elements["example-select"].addEventListener("change", loadSelectedExample);
    elements["analyze-button"].addEventListener("click", analyze);
    elements["tour-button"].addEventListener("click", toggleTour);
    elements["previous-stage"].addEventListener("click", () => {
        setStage(state.activeStage - 1);
    });
    elements["next-stage"].addEventListener("click", () => {
        setStage(state.activeStage + 1);
    });
    document.querySelectorAll(".stage").forEach((button) => {
        button.addEventListener("click", () => {
            stopTour();
            setStage(Number(button.dataset.stage));
        });
    });
}

async function loadExamples() {
    try {
        const response = await fetch("/api/examples");
        const payload = await response.json();
        state.examples = payload.examples;
        elements["example-select"].innerHTML = state.examples
            .map((example) => `<option value="${escapeHtml(example.id)}">${escapeHtml(example.title)}</option>`)
            .join("");
        loadSelectedExample();
    } catch (error) {
        showToast(`Could not load examples: ${error.message}`);
    }
}

async function checkHealth() {
    try {
        const response = await fetch("/api/health");
        const payload = await response.json();
        if (!payload.ok || !payload.compiler) throw new Error("compiler unavailable");
        elements["connection-status"].classList.remove("offline");
        elements["connection-status"].lastChild.textContent = " Local compiler ready";
    } catch {
        elements["connection-status"].classList.add("offline");
        elements["connection-status"].lastChild.textContent = " Compiler unavailable";
    }
}

function loadSelectedExample() {
    const selected = state.examples.find(
        (example) => example.id === elements["example-select"].value,
    );
    if (!selected) return;
    elements["source-editor"].value = selected.source;
    elements["example-note"].textContent = selected.description;
    state.result = null;
    updateEditorStats();
    renderEmptyViews();
}

function updateEditorStats() {
    const source = elements["source-editor"].value;
    const lines = source ? source.split("\n").length : 1;
    elements["line-numbers"].textContent = Array.from(
        { length: lines },
        (_, index) => index + 1,
    ).join("\n");
    elements["line-count"].textContent = `${lines} ${lines === 1 ? "line" : "lines"}`;
    elements["character-count"].textContent = `${source.length} chars`;
}

function markResultsStale() {
    if (!state.result) return;
    document.querySelectorAll(".stage.complete").forEach((stage) => {
        stage.classList.remove("complete");
    });
    elements["example-note"].textContent =
        "Source changed. Run the pipeline to refresh every compiler stage.";
}

async function analyze() {
    stopTour();
    const source = elements["source-editor"].value;
    if (!source.trim()) {
        showToast("Enter a source program before running the pipeline.");
        return;
    }
    showLoading(true);
    const messages = [
        "Scanning source characters...",
        "Building the token stream...",
        "Constructing the syntax tree...",
        "Resolving names and types...",
        "Generating native forms...",
    ];
    let messageIndex = 0;
    const messageTimer = setInterval(() => {
        messageIndex = Math.min(messageIndex + 1, messages.length - 1);
        elements["loading-message"].textContent = messages[messageIndex];
    }, 430);

    try {
        const response = await fetch("/api/analyze", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ source }),
        });
        const payload = await response.json();
        if (!response.ok || payload.fatal || payload.error) {
            throw new Error(payload.fatal || payload.error || "Analysis failed");
        }
        state.result = payload;
        renderResult();
        setStage(payload.ok ? 1 : 3);
        showToast(
            payload.ok
                ? `Pipeline complete in ${payload.timings.totalMs} ms`
                : `${payload.stats.errors} error${payload.stats.errors === 1 ? "" : "s"} found`,
        );
    } catch (error) {
        showToast(error.message);
    } finally {
        clearInterval(messageTimer);
        showLoading(false);
    }
}

function renderResult() {
    renderSourceStage();
    renderTokens();
    renderAst();
    renderSemantics();
    renderCodegen();
    renderExecution();
    updatePipelineCompletion();
}

function renderEmptyViews() {
    const empty = (icon, title, message) => `
        <div class="empty-state">
            <div>
                <div class="empty-icon">${icon}</div>
                <strong>${title}</strong>
                <p>${message}</p>
            </div>
        </div>`;
    elements["source-view"].innerHTML = empty(
        "{}",
        "Your program begins here",
        "Run the pipeline to measure the source and follow it through each transformation.",
    );
    elements["tokens-view"].innerHTML = empty(
        "Aa",
        "No token stream yet",
        "Lexical analysis will classify every meaningful piece of source text.",
    );
    elements["ast-view"].innerHTML = empty(
        "⌘",
        "No syntax tree yet",
        "The parser will turn the flat token stream into a hierarchical program model.",
    );
    elements["semantics-view"].innerHTML = empty(
        "✓",
        "No semantic model yet",
        "Scopes, symbols, types, warnings, and errors appear after analysis.",
    );
    elements["codegen-view"].innerHTML = empty(
        "01",
        "No generated code yet",
        "Code generation only proceeds after parsing and semantic checks succeed.",
    );
    elements["execution-view"].innerHTML = empty(
        "▶",
        "Nothing has executed",
        "A valid program will be compiled to a native executable and run locally.",
    );
}

function setStage(index) {
    state.activeStage = Math.max(0, Math.min(STAGES.length - 1, index));
    document.querySelectorAll(".stage").forEach((stage) => {
        stage.classList.toggle(
            "active",
            Number(stage.dataset.stage) === state.activeStage,
        );
    });
    document.querySelectorAll(".stage-view").forEach((view) => {
        view.classList.toggle(
            "active",
            Number(view.dataset.view) === state.activeStage,
        );
    });
    const stage = STAGES[state.activeStage];
    elements["stage-title"].textContent = stage.title;
    elements["stage-counter"].textContent = `${state.activeStage + 1} / ${STAGES.length}`;
    elements["stage-explainer"].innerHTML = `
        <div class="explainer-icon">${stage.icon}</div>
        <div>
            <strong>${stage.heading}</strong>
            <p>${stage.body}</p>
        </div>`;
    elements["previous-stage"].disabled = state.activeStage === 0;
    elements["next-stage"].disabled = state.activeStage === STAGES.length - 1;
}

function updatePipelineCompletion() {
    document.querySelectorAll(".stage").forEach((stage) => {
        const index = Number(stage.dataset.stage);
        const complete =
            index <= 3 ||
            (state.result.ok && index <= 4) ||
            (state.result.execution.status === "completed" && index === 5);
        stage.classList.toggle("complete", complete);
    });
}

function renderSourceStage() {
    const stats = state.result.stats;
    const source = elements["source-editor"].value;
    const nonWhitespace = source.replace(/\s/g, "").length;
    elements["source-view"].innerHTML = `
        <div class="metric-grid">
            ${metric("Lines", stats.lines)}
            ${metric("Characters", source.length)}
            ${metric("Non-whitespace", nonWhitespace)}
            ${metric("Inspection", `${state.result.timings.inspectionMs} ms`)}
        </div>
        <div class="visual-card">
            <div class="card-heading">
                <strong>Source map</strong>
                <span>Each row keeps its original location</span>
            </div>
            ${renderCode(source, "c")}
        </div>`;
}

function renderTokens() {
    const tokens = state.result.tokens;
    const categories = new Set(tokens.map((token) => token.category)).size;
    elements["tokens-view"].innerHTML = `
        <div class="metric-grid">
            ${metric("Tokens", tokens.length)}
            ${metric("Categories", categories)}
            ${metric("First token", tokens[0]?.kind || "none")}
            ${metric("Last line", tokens.at(-1)?.line || 0)}
        </div>
        <div class="visual-card">
            <div class="card-heading">
                <strong>Token stream</strong>
                <span>Click a token to locate it in source</span>
            </div>
            <div class="token-stream">
                ${tokens
                    .map(
                        (token, index) => `
                        <button class="token-chip ${token.category}" data-token="${index}"
                            title="${escapeHtml(token.kind)} at ${token.line}:${token.column}">
                            ${escapeHtml(token.lexeme)}
                        </button>`,
                    )
                    .join("")}
            </div>
        </div>
        <div class="visual-card" style="margin-top: 12px">
            <div class="card-heading">
                <strong>Token details</strong>
                <span>Location survives later stages</span>
            </div>
            <div class="token-table-wrap">
                <table class="data-table">
                    <thead><tr><th>#</th><th>Lexeme</th><th>Kind</th><th>Category</th><th>Location</th></tr></thead>
                    <tbody>
                        ${tokens
                            .map(
                                (token, index) => `
                                <tr>
                                    <td>${index + 1}</td>
                                    <td><code>${escapeHtml(token.lexeme)}</code></td>
                                    <td>${escapeHtml(token.kind)}</td>
                                    <td>${escapeHtml(token.category)}</td>
                                    <td>${token.line}:${token.column}</td>
                                </tr>`,
                            )
                            .join("")}
                    </tbody>
                </table>
            </div>
        </div>`;
    elements["tokens-view"].querySelectorAll("[data-token]").forEach((button) => {
        button.addEventListener("click", () => {
            focusSourceToken(tokens[Number(button.dataset.token)]);
        });
    });
}

function renderAst() {
    const tree = parseIndentedTree(state.result.ast);
    elements["ast-view"].innerHTML = `
        <div class="visual-card">
            <div class="card-heading">
                <strong>Abstract syntax tree</strong>
                <div class="ast-toolbar">
                    <button class="mini-button" data-tree-action="expand">Expand all</button>
                    <button class="mini-button" data-tree-action="collapse">Collapse</button>
                </div>
            </div>
            <div class="ast-tree">${renderTreeNodes(tree)}</div>
        </div>`;
    elements["ast-view"].querySelectorAll(".tree-label:not(.leaf)").forEach((label) => {
        label.addEventListener("click", () => {
            label.closest(".tree-node").classList.toggle("collapsed");
            label.querySelector(".tree-toggle").textContent =
                label.closest(".tree-node").classList.contains("collapsed") ? "▸" : "▾";
        });
    });
    elements["ast-view"].querySelectorAll("[data-tree-action]").forEach((button) => {
        button.addEventListener("click", () => {
            const collapse = button.dataset.treeAction === "collapse";
            elements["ast-view"].querySelectorAll(".tree-node").forEach((node) => {
                if (node.querySelector(":scope > .tree-list")) {
                    node.classList.toggle("collapsed", collapse);
                    const toggle = node.querySelector(":scope > .tree-label .tree-toggle");
                    if (toggle) toggle.textContent = collapse ? "▸" : "▾";
                }
            });
        });
    });
}

function renderSemantics() {
    const diagnostics = state.result.diagnostics;
    const symbols = state.result.symbols;
    const scopes = new Set(symbols.map((symbol) => symbol.scope)).size;
    const diagnosticHtml = diagnostics.length
        ? diagnostics
              .map(
                  (item) => `
                  <div class="diagnostic ${item.severity}" data-line="${item.line}" data-column="${item.column}">
                      <span class="diagnostic-badge">${escapeHtml(item.severity)}</span>
                      <p>${escapeHtml(item.message)}</p>
                      <span class="diagnostic-location">${item.line}:${item.column}</span>
                  </div>`,
              )
              .join("")
        : `
            <div class="diagnostic success">
                <span class="diagnostic-badge">valid</span>
                <p>All names resolved and every semantic rule passed.</p>
                <span class="diagnostic-location">0 errors</span>
            </div>`;

    elements["semantics-view"].innerHTML = `
        <div class="metric-grid">
            ${metric("Symbols", symbols.length)}
            ${metric("Scopes", scopes)}
            ${metric("Errors", state.result.stats.errors)}
            ${metric("Warnings", state.result.stats.warnings)}
        </div>
        <div class="two-column">
            <div class="visual-card">
                <div class="card-heading">
                    <strong>Diagnostics</strong>
                    <span>Click to jump to source</span>
                </div>
                <div class="diagnostic-list" style="padding: 12px">${diagnosticHtml}</div>
            </div>
            <div class="visual-card">
                <div class="card-heading">
                    <strong>Symbol table</strong>
                    <span>Declarations grouped by scope</span>
                </div>
                <div class="symbol-table-wrap">
                    <table class="data-table">
                        <thead><tr><th>Scope</th><th>Name</th><th>Kind</th><th>Type</th></tr></thead>
                        <tbody>
                            ${symbols
                                .map(
                                    (symbol) => `
                                    <tr title="${escapeHtml(symbol.detail)} · line ${symbol.line}">
                                        <td><span class="scope-pill">${escapeHtml(symbol.scope)}</span></td>
                                        <td><code>${escapeHtml(symbol.name)}</code></td>
                                        <td><span class="kind-pill">${escapeHtml(symbol.kind)}</span></td>
                                        <td>${escapeHtml(symbol.type)}</td>
                                    </tr>`,
                                )
                                .join("")}
                        </tbody>
                    </table>
                </div>
            </div>
        </div>`;
    elements["semantics-view"].querySelectorAll(".diagnostic[data-line]").forEach((item) => {
        item.addEventListener("click", () => {
            focusSourceLocation(Number(item.dataset.line), Number(item.dataset.column), 1);
        });
    });
}

function renderCodegen() {
    if (!state.result.ok) {
        elements["codegen-view"].innerHTML = blockedStage(
            "Code generation stopped",
            "The compiler does not emit native code while semantic errors remain. Fix the diagnostics, then run the pipeline again.",
        );
        return;
    }
    elements["codegen-view"].innerHTML = `
        <div class="metric-grid">
            ${metric("Generated C", `${state.result.generatedC.split("\n").length} lines`)}
            ${metric("Assembly", `${state.result.assembly.split("\n").length} lines`)}
            ${metric("Backend", `${state.result.timings.backendMs} ms`)}
            ${metric("Target", "x86-64")}
        </div>
        <div class="visual-card">
            <div class="card-heading">
                <div class="code-tabs">
                    <button class="code-tab active" data-code-mode="c">Generated C</button>
                    <button class="code-tab" data-code-mode="assembly">Assembly</button>
                </div>
                <button class="mini-button" id="copy-code">Copy</button>
            </div>
            <div id="generated-code">${renderCode(state.result.generatedC, "c")}</div>
        </div>`;
    elements["codegen-view"].querySelectorAll("[data-code-mode]").forEach((button) => {
        button.addEventListener("click", () => {
            state.codeMode = button.dataset.codeMode;
            elements["codegen-view"].querySelectorAll("[data-code-mode]").forEach((tab) => {
                tab.classList.toggle("active", tab === button);
            });
            const code =
                state.codeMode === "c"
                    ? state.result.generatedC
                    : state.result.assembly;
            document.getElementById("generated-code").innerHTML = renderCode(
                code,
                state.codeMode,
            );
        });
    });
    document.getElementById("copy-code").addEventListener("click", async () => {
        const code =
            state.codeMode === "c" ? state.result.generatedC : state.result.assembly;
        await navigator.clipboard.writeText(code);
        showToast("Generated code copied.");
    });
}

function renderExecution() {
    if (!state.result.ok) {
        elements["execution-view"].innerHTML = blockedStage(
            "Execution blocked",
            "Invalid programs cannot produce an executable. The semantic stage explains exactly what must be repaired.",
        );
        return;
    }
    const execution = state.result.execution;
    const output = [
        "$ ./program",
        execution.stdout || "",
        execution.stderr ? `\n[stderr]\n${execution.stderr}` : "",
        `\n[process exited with code ${execution.exitCode ?? "—"}]`,
    ].join("\n");
    elements["execution-view"].innerHTML = `
        <div class="execution-summary">
            <span class="status-chip ${execution.exitCode === 0 ? "good" : ""}">
                status: ${escapeHtml(execution.status)}
            </span>
            <span class="status-chip">exit: ${execution.exitCode ?? "—"}</span>
            <span class="status-chip">runtime: ${state.result.timings.executionMs} ms</span>
            <span class="status-chip">timeout: ${execution.timedOut ? "yes" : "no"}</span>
        </div>
        <div class="terminal">
            <div class="terminal-bar">
                <div class="terminal-dots"><i></i><i></i><i></i></div>
                <span>local native process</span>
            </div>
            <pre class="terminal-output">${escapeHtml(output)}</pre>
        </div>`;
}

function parseIndentedTree(text) {
    const root = [];
    const stack = [{ depth: -1, children: root }];
    text
        .split("\n")
        .filter(Boolean)
        .forEach((line) => {
            const spaces = line.match(/^ */)[0].length;
            const depth = Math.floor(spaces / 2);
            const node = { label: line.trim(), children: [] };
            while (stack.at(-1).depth >= depth) stack.pop();
            stack.at(-1).children.push(node);
            stack.push({ depth, children: node.children });
        });
    return root;
}

function renderTreeNodes(nodes) {
    return `<ul class="tree-list">${nodes
        .map((node) => {
            const hasChildren = node.children.length > 0;
            return `
                <li class="tree-node">
                    <span class="tree-label ${hasChildren ? "" : "leaf"}">
                        <span class="tree-toggle">${hasChildren ? "▾" : "•"}</span>
                        ${escapeHtml(node.label)}
                    </span>
                    ${hasChildren ? renderTreeNodes(node.children) : ""}
                </li>`;
        })
        .join("")}</ul>`;
}

function renderCode(code, mode) {
    const lines = (code || "No output generated.").split("\n");
    return `<pre class="code-view">${lines
        .map((line) => `<span class="code-line">${highlightLine(line, mode)}</span>`)
        .join("")}</pre>`;
}

function highlightLine(line, mode) {
    let escaped = escapeHtml(line);
    if (mode === "assembly") {
        escaped = escaped.replace(
            /^(\s*)([A-Za-z.][\w.]*:)/,
            '$1<span class="code-keyword">$2</span>',
        );
        escaped = escaped.replace(
            /(\$?-?\b\d+\b)/g,
            '<span class="code-number">$1</span>',
        );
        return escaped;
    }
    const commentIndex = escaped.indexOf("//");
    let comment = "";
    if (commentIndex >= 0) {
        comment = `<span class="code-comment">${escaped.slice(commentIndex)}</span>`;
        escaped = escaped.slice(0, commentIndex);
    }
    escaped = escaped.replace(
        /(&quot;.*?&quot;|'.*?')/g,
        '<span class="code-string">$1</span>',
    );
    escaped = escaped.replace(
        /\b(int|float|double|char|void|if|else|for|while|do|switch|case|default|break|continue|return|extern)\b/g,
        '<span class="code-keyword">$1</span>',
    );
    escaped = escaped.replace(
        /\b(\d+(?:\.\d+)?)\b/g,
        '<span class="code-number">$1</span>',
    );
    return escaped + comment;
}

function metric(label, value) {
    return `<div class="metric"><span>${escapeHtml(String(label))}</span><strong>${escapeHtml(String(value))}</strong></div>`;
}

function blockedStage(title, message) {
    return `
        <div class="empty-state">
            <div>
                <div class="empty-icon">×</div>
                <strong>${escapeHtml(title)}</strong>
                <p>${escapeHtml(message)}</p>
            </div>
        </div>`;
}

function focusSourceToken(token) {
    focusSourceLocation(token.line, token.column, token.lexeme.length);
}

function focusSourceLocation(line, column, length) {
    const editor = elements["source-editor"];
    const lines = editor.value.split("\n");
    const offset =
        lines.slice(0, Math.max(0, line - 1)).reduce((sum, value) => sum + value.length + 1, 0) +
        Math.max(0, column - 1);
    editor.focus();
    editor.setSelectionRange(offset, offset + Math.max(1, length));
    const lineHeight = parseFloat(getComputedStyle(editor).lineHeight) || 21;
    editor.scrollTop = Math.max(0, (line - 4) * lineHeight);
    elements["line-numbers"].scrollTop = editor.scrollTop;
}

function toggleTour() {
    if (state.tourTimer) {
        stopTour();
        return;
    }
    elements["tour-button"].innerHTML = '<span class="play-icon">■</span> Stop tour';
    setStage(0);
    state.tourTimer = setInterval(() => {
        if (state.activeStage >= STAGES.length - 1) {
            stopTour();
        } else {
            setStage(state.activeStage + 1);
        }
    }, 2200);
}

function stopTour() {
    if (!state.tourTimer) return;
    clearInterval(state.tourTimer);
    state.tourTimer = null;
    elements["tour-button"].innerHTML = '<span class="play-icon">▶</span> Auto tour';
}

function showLoading(visible) {
    elements["loading-overlay"].hidden = !visible;
    elements["analyze-button"].disabled = visible;
}

let toastTimer;
function showToast(message) {
    clearTimeout(toastTimer);
    elements["toast"].textContent = message;
    elements["toast"].classList.add("visible");
    toastTimer = setTimeout(() => {
        elements["toast"].classList.remove("visible");
    }, 3200);
}

function escapeHtml(value) {
    return String(value)
        .replaceAll("&", "&amp;")
        .replaceAll("<", "&lt;")
        .replaceAll(">", "&gt;")
        .replaceAll('"', "&quot;");
}
