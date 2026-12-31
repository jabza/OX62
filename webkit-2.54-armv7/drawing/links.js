// Finds what can be pressed on a page, in the order it is read, marks the chosen one and says where
// to press. Runs in a world of its own: the page can't see or change these names.
(() => {
'use strict';
const SELECT = 'a[href],area[href],button,input:not([type=hidden]),select,textarea,summary,iframe,video,audio[controls],' +
    '[contenteditable=""],[contenteditable=true],[role=button],[role=link],[role=checkbox],[role=radio],[role=switch],[role=tab],' +
    '[role=menuitem],[role=option],[role=combobox],[role=textbox],[role=searchbox],[role=slider],[onclick],[tabindex]';
const main = window === top;
let chosen = null;       // the chosen element
let box = null;          // the mark round it
let port = null;         // in a frame: the way to the page around it
const inside = new Map; // iframe -> port, for frames of other sites

const say = m => { try { webkit.messageHandlers.ox.postMessage(m); } catch {} };

// Every element, also those inside shadow roots and frames of the same site, in reading order.
function* all(root) {
    const w = document.createTreeWalker(root, NodeFilter.SHOW_ELEMENT);
    for (let e = w.nextNode(); e; e = w.nextNode()) {
        yield e;
        if (e.shadowRoot) yield* all(e.shadowRoot);
    }
}
function pressable(e) {
    if (e === box) return false;
    if (e.matches(SELECT)) {
        if (e.disabled || e.getAttribute('aria-disabled') === 'true') return false;
        if (e.matches('[tabindex="-1"]') && !e.matches('a[href],button,input,select,textarea,summary,[role]')) return false;
        return true;
    }
    // Things made pressable by script only: the hand is shown over them, but not over what holds them.
    if (e.childElementCount > 3) return false;
    const s = getComputedStyle(e);
    return s.cursor === 'pointer' && (!e.parentElement || getComputedStyle(e.parentElement).cursor !== 'pointer');
}
function rects(e) {
    if (e.matches('input[type=checkbox],input[type=radio]') && e.labels && e.labels.length) {
        const r = e.getBoundingClientRect();
        if (r.width < 4 || getComputedStyle(e).opacity === '0') return [...e.labels[0].getClientRects()];
    }
    return [...e.getClientRects()];
}
// Where it can really be pressed: a point inside the part that is seen, and not under something else.
function spot(e) {
    const s = getComputedStyle(e);
    if (s.visibility !== 'visible' || s.pointerEvents === 'none' || s.display === 'none') return null;
    for (const r of rects(e)) {
        const x0 = Math.max(r.left, 0), y0 = Math.max(r.top, 0), x1 = Math.min(r.right, innerWidth), y1 = Math.min(r.bottom, innerHeight);
        if (x1 - x0 < 3 || y1 - y0 < 3) continue;
        for (const [fx, fy] of [[.5, .5], [.15, .5], [.85, .5], [.5, .2], [.5, .8]]) {
            const x = x0 + (x1 - x0) * fx, y = y0 + (y1 - y0) * fy;
            let hit = document.elementFromPoint(x, y);
            while (hit && hit.shadowRoot && hit.shadowRoot.elementFromPoint(x, y) && hit.shadowRoot.elementFromPoint(x, y) !== hit) hit = hit.shadowRoot.elementFromPoint(x, y);
            for (let h = hit; h; h = h.parentNode || h.host) if (h === e || (e.labels && [...e.labels].includes(h))) return {x, y};
        }
    }
    return null;
}
function list(filter) {
    const out = [];
    let last = null;
    for (const e of all(document)) {
        if (!pressable(e)) continue;
        if (filter && !filter(e)) continue;
        // One in another counts once (a button's picture); so does a picture and a headline that go to the same page.
        if (out.length && out.at(-1).contains(e) && e.localName !== 'input' && !(e.href && e.href !== out.at(-1).href)) continue;
        if (last && e.href && last.href === e.href && near(last, e)) { if (e.textContent.trim().length > last.textContent.trim().length) out[out.length - 1] = last = e; continue; }
        out.push(last = e);
    }
    return out;
}
const near = (a, b) => { const p = a.getBoundingClientRect(), q = b.getBoundingClientRect(); return q.top - p.bottom < 60 && p.top - q.bottom < 60 && q.left - p.right < 60 && p.left - q.right < 60; };
const seen = e => !!spot(e);
const drawn = e => { const r = e.getBoundingClientRect(); return r.width > 2 && r.height > 2 && getComputedStyle(e).visibility === 'visible'; };

// The mark: a frame in the top layer, so nothing on the page covers it, and it scrolls with the page.
// Written property by property: many sites refuse any <style> they didn't bring along, ours too.
const look = {edge: '#ffd60a', dark: '#101418'};
const put = (what, v) => box.style.setProperty(what, v, 'important');
function mark(e) {
    if (!e) { if (box) box.remove(), box = null; return; }
    if (!box || !box.isConnected) {
        box = document.createElement('ox-mark');
        box.popover = 'manual';
        const all = {all: 'initial', display: 'block', position: 'absolute', 'pointer-events': 'none', background: 'none', overflow: 'visible', 'box-sizing': 'border-box', border: '3px solid ' + look.edge,
            'border-radius': '6px', outline: '2px solid ' + look.dark, 'box-shadow': 'inset 0 0 0 2px ' + look.dark};
        for (const k in all) put(k, all[k]);
        document.documentElement.append(box);
    }
    try { if (!box.matches(':popover-open')) box.showPopover(); } catch {}
    place(e);
}
function place(e) {
    let r = rects(e).filter(r => r.width > 2 && r.height > 2);
    if (!r.length) r = [e.getBoundingClientRect()];
    const x0 = Math.min(...r.map(r => r.left)), y0 = Math.min(...r.map(r => r.top)), x1 = Math.max(...r.map(r => r.right)), y1 = Math.max(...r.map(r => r.bottom));
    const s = document.scrollingElement || document.documentElement;
    const l = Math.max(0, x0 - 5) + scrollX, t = Math.max(-scrollY, y0 - 5) + scrollY;
    put('left', l + 'px'), put('top', t + 'px');
    put('width', Math.min(x1 + 5 + scrollX, s.clientWidth + scrollX) - l + 'px');
    put('height', y1 + 5 + scrollY - t + 'px');
}
let due = false;
const follow = () => { if (chosen && box && !due) { due = true; requestAnimationFrame(() => { due = false; if (chosen && chosen.isConnected && box) place(chosen); }); } };
addEventListener('scroll', e => { if (e.target !== document) follow(); }, {capture: true, passive: true});
addEventListener('resize', follow, {passive: true});

function choose(e) {
    chosen = e;
    mark(e);
    // The page's own focus goes along, so its menus open and Enter works; a box is only written in after a press.
    if (e.matches('a[href],button,summary,[tabindex]') && !e.matches('iframe')) try { e.focus({preventScroll: true}); } catch {}
    else if (document.activeElement && document.activeElement !== e) document.activeElement.blur();
    return e;
}
const words = e => (e.getAttribute('aria-label') || e.innerText || e.value || e.title || e.placeholder || (e.querySelector && e.querySelector('img') || {}).alt || e.localName || '').trim().replace(/\s+/g, ' ').slice(0, 80);

const api = {
    // One link further (or back). Past the last one that is seen, the page moves on to the next.
    step(n) {
        const way = Math.sign(n);
        let left = Math.abs(n), found = null, moved = 0;
        const seq = list();
        let i = chosen && chosen.isConnected ? seq.indexOf(chosen) : -1;
        if (i >= 0 && !seen(chosen)) i = -1; // scrolled away with the big knob: start from what is seen
        if (i < 0) {
            const now = seq.filter(seen);
            if (now.length) { found = way > 0 ? now[0] : now.at(-1); --left; i = seq.indexOf(found); }
            else i = way > 0 ? seq.findIndex(e => e.getBoundingClientRect().top >= innerHeight) - 1 : seq.findLastIndex(e => drawn(e) && e.getBoundingClientRect().bottom <= 0) + 1;
        }
        for (; left > 0; --left) {
            let k = i + way;
            while (k >= 0 && k < seq.length && !seen(seq[k])) {
                // Not seen: covered, or further on. What is further on is brought in, what is covered is left out.
                const r = seq[k].getBoundingClientRect();
                if (drawn(seq[k]) && (way > 0 ? r.bottom > innerHeight - 2 : r.top < 2)) {
                    if (way > 0 ? r.top > innerHeight * 1.9 : r.bottom < -innerHeight * .9) { moved = way * innerHeight * .8; k = null; break; }
                    seq[k].scrollIntoView({block: way > 0 ? 'center' : 'center', behavior: 'instant'});
                    if (seen(seq[k])) break;
                }
                k += way;
            }
            if (k === null) { scrollBy({top: moved, behavior: 'instant'}); break; }
            if (k < 0 || k >= seq.length) { if (way < 0) scrollTo({top: 0}); break; }
            i = k, found = seq[k];
        }
        if (found) choose(found);
        return chosen ? {what: words(chosen), kind: chosen.localName, moved: scrollY} : {kind: '', moved};
    },
    press() {
        if (!chosen || !chosen.isConnected) return null;
        const p = spot(chosen);
        if (!p) return null;
        if (chosen.matches('input:not([type=checkbox]):not([type=radio]):not([type=button]):not([type=submit]):not([type=range]),textarea')) chosen.focus();
        return p;
    },
    clear() { chosen = null; mark(null); },
    where() { const s = document.scrollingElement || document.documentElement; if (s) say({top: scrollY / Math.max(1, s.scrollHeight - innerHeight) * 1000 | 0, all: Math.min(65535, s.scrollHeight)}); },
    colours(edge, dark) { look.edge = edge, look.dark = dark; if (box) { box.remove(); box = null; if (chosen) mark(chosen); } },
    // For the comparison with WebKit's own ways: where the ring is, whether somebody could see and press it, and what else could have been.
    probe(own) { let e = document.activeElement; while (e && e.shadowRoot && e.shadowRoot.activeElement) e = e.shadowRoot.activeElement; if (own) e = chosen; const all = list(), can = all.map((x, i) => seen(x) ? i : -1).filter(i => i >= 0);
        if (!e || e === document.body) return {kind: '', can}; return {kind: e.localName, what: words(e), seen: seen(e), at: all.indexOf(e), can}; },
    count() { const s = list(); return {all: s.length, seen: s.filter(seen).map(e => [e.localName, words(e), Math.round(e.getBoundingClientRect().left), Math.round(e.getBoundingClientRect().top)])}; },
};
const boxes = 'input:not([type=checkbox]):not([type=radio]):not([type=button]):not([type=submit]):not([type=reset]):not([type=range]):not([type=file]):not([type=color]),textarea,[contenteditable=""],[contenteditable=true]';
addEventListener('focusin', e => { const t = e.composedPath()[0]; say({typing: !!(t.matches && t.matches(boxes))}); }, true);
addEventListener('focusout', () => say({typing: false}), true);
globalThis.ox = api;
})();
