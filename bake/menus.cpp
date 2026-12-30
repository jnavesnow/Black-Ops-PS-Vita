// build/menus <zone,zone...> [menu name]: the menus of zones as text: windows, texts, pictures, conditions and what each event runs. Without a name: the list of menus.
#include "zone.h"
struct Rect { float x, y, w, h; int ha, va; };
struct Rpn { int type; int pad; int dt; int pad2; union { int i; float f; const char *s; }; }; // the function's number stands where the constant's type would
struct Exp { const char *file; int line, n; Rpn *rpn; };
struct Cond { u8 onTrue; int construct, block; Cond *next; };
struct Script { Cond *pre; Exp cond; int type; u8 onTrue; const char *action; int block, construct; Script *next; };
struct Handler { const char *name; Script *s; Handler *next; };
struct Key { int key; Script *s; Key *next; };
struct Win { const char *name; Rect r, rc; const char *group; u8 style, border, modal, sides; float fts, fs; int od, odf; float bs; int st, dyn, next; float fore[4], back[4], bord[4], outl[4]; float rot; Material *bg; };
struct Item;
struct Menu { Win w; const char *font; int full, ui3d, items, fontIndex, cursor, fadeCycle, priority; float fades[4]; int slide[4]; Rect init; int t[4]; Handler *on; Key *key; Exp vis; u64 show, hide; const char *allowed, *sound; int track, control; float focus[4], disable[4]; Exp rx, ry; Item **it; };
struct Cols { int style, max; Rect r; };
struct MCell { int type, max; const char *s; }; struct Row { MCell *c; const char *ev, *foc; u8 dis; int status, name; };
struct ListBox { int mouse, cur, start, end, pad; float ew, eh; int cols; float special; Cols col[16]; int notsel, nobar, paging; float c[20]; Material *sel, *bgl, *hl; int nob; Row *rows; int maxRows, rowCount; };
struct Multi { const char *list[32], *str[32]; float v[32]; int n, only, strDef; };
struct Edit { int cur; float lo, hi, def, range; int max, gnext, paint, off; };
struct Focus { const char *a, *b, *c, *d; Key *key; void *data; };
struct Text { Rect r; int align, font, flags, mode; float x, y, scale; int style; const char *text; Exp *exp; Focus *f; };
struct Anim { const char *name; Rect r; float bs, c[16], scale, rot; Handler *on; };
struct AnimInfo { int n; Anim **a; };
struct Item { Win w; int type, dataType, track; const char *dvar, *dvarTest, *enable; int flags; void *data; Menu *parent; Exp *rect; Exp vis; u64 show, hide; Exp alpha; int ui3d; Handler *on; AnimInfo *anim; };
static_assert(sizeof(Item) == 336 && sizeof(Menu) == 456, "sizes");
static std::vector<std::string> F; static const char *OPS[] = { "noop", ")", "*", "/", "%", "+", "-", "neg", "!", "<", "<=", ">", ">=", "==", "!=", "&&", "||", "(", ",", "&", "|", "~", "<<", ">>" };
static const char *q(const char *s) { return s ? s : ""; }
static void ex(const char *what, const Exp *e, const char *in) { if (!e || !e->rpn || !e->n) return; printf("%s%s [", in, what); for (int i = 0; i < e->n && e->rpn[i].type != 3; ++i) { const Rpn &r = e->rpn[i]; if (r.type == 0) { if (r.dt == 2) printf("\"%s\" ", q(r.s)); else if (r.dt == 1) printf("%g ", r.f); else printf("%d ", r.i); } else { const int op = r.dt; printf("%s ", op < 24 ? OPS[op] : op - 24 < (int)F.size() ? F[op - 24].c_str() : "?"); } } puts("]"); }
static void run(const char *what, const Script *s, const char *in) { for (; s; s = s->next) { printf("%son %s", in, what); for (Cond *c = s->pre; c; c = c->next) printf(" needs%d.%d%s", c->construct, c->block, c->onTrue ? "" : "!"); printf(" type %d %d.%d%s: %s\n", s->type, s->construct, s->block, s->onTrue ? "" : "!", q(s->action)); ex("  if", &s->cond, in); } }
static void hand(const Handler *h, const Key *k, const char *in) { for (; h; h = h->next) run(q(h->name), h->s, in); for (; k; k = k->next) { char t[32]; snprintf(t, sizeof t, "key%d", k->key); run(t, k->s, in); } }
static void win(const Win &w, const char *in) { printf("%sat %g %g, %g x %g (%d %d), style %d border %d draw %d/%x static %x fore %g %g %g %g back %g %g %g %g%s%s%s%s\n", in, w.r.x, w.r.y, w.r.w, w.r.h, w.r.ha, w.r.va, w.style, w.border, w.od, w.odf, w.st, w.fore[0], w.fore[1], w.fore[2], w.fore[3], w.back[0], w.back[1], w.back[2], w.back[3], w.bg ? " picture " : "", w.bg ? w.bg->name : "", w.group ? " group " : "", q(w.group)); }
static void menu(const Menu *m) {
    printf("MENU %s: %d items, full %d ui3d %d priority %d%s%s\n", q(m->w.name), m->items, m->full, m->ui3d, m->priority, m->sound ? " sound " : "", q(m->sound)); win(m->w, "  "); ex("visible", &m->vis, "  "); ex("x", &m->rx, "  "); ex("y", &m->ry, "  "); hand(m->on, m->key, "  "); if (m->allowed) printf("  allowed %s\n", m->allowed);
    for (int i = 0; i < m->items; ++i) { const Item *t = m->it[i]; if (!t) continue; printf("  ITEM %d %s: type %d data %d\n", i, q(t->w.name), t->type, t->dataType); win(t->w, "    "); if (t->dvar || t->dvarTest || t->enable) printf("    dvar %s test %s enable %s flags %x\n", q(t->dvar), q(t->dvarTest), q(t->enable), t->flags);
        ex("visible", &t->vis, "    "); if (t->rect) { const char *N[4] = { "x", "y", "w", "h" }; for (int k = 0; k < 4; ++k) ex(N[k], &t->rect[k], "    "); } ex("alpha", &t->alpha, "    ");
        if (t->data) { const Focus *f = nullptr; switch (t->type) { case 1: case 3: case 15: case 0x12: case 0x14: case 4: case 10: case 5: case 14: case 7: case 13: case 9: case 12: case 16: case 8: case 11: case 0x16: { const Text *x = (Text *)t->data; printf("    text '%s' scale %g font %d align %d style %d at %g %g\n", q(x->text), x->scale, x->font, x->align, x->style, x->x, x->y); ex("text", x->exp, "    "); if (t->type != 15 && t->type != 1 && t->type != 0x12) f = x->f; break; } case 2: ex("picture", (Exp *)t->data, "    "); break; case 6: ex("value", (Exp *)t->data, "    "); break; case 0x15: case 0x13: f = (Focus *)t->data; break; }
            if (f) { hand(nullptr, f->key, "    "); if (f->data) { if (t->type == 4) { const ListBox *l = (ListBox *)f->data; printf("    list: element %g x %g, special %g, %d columns, %d rows\n", l->ew, l->eh, l->special, l->cols, l->rowCount); } else if (t->type == 10) { const Multi *m = (Multi *)f->data; printf("    choices%s:", m->strDef ? " (words)" : ""); for (int k = 0; k < m->n && k < 32; ++k) printf(" %s=%s/%g", q(m->list[k]), q(m->str[k]), m->v[k]); puts(""); } else if (t->type == 11) printf("    choices of %s\n", *(const char **)f->data); else { const Edit *e = (Edit *)f->data; printf("    field %g to %g, first %g, letters %d\n", e->lo, e->hi, e->def, e->max); } } } }
        hand(t->on, nullptr, "    "); if (t->anim) printf("    %d animation states\n", t->anim->n); }
}
int main(int n, char **a) {
    std::vector<Zone *> Z; std::string zs = a[1]; for (size_t p = 0; p < zs.size();) { size_t e = zs.find(',', p); if (e == std::string::npos) e = zs.size(); Z.push_back(zoneRead("build/kbz/" + zs.substr(p, e - p) + ".kbz")); p = e + 1; }
    struct Raw { const char *name; int len; const u8 *buf; }; for (Zone *z : Z) for (auto &x : z->assets) if (x.type == 0x25 || x.type == 0x26 || x.type == 0x24) { const Raw *r = (Raw *)x.p; if (r->name && !strcmp(r->name, "expressions/functions.txt") && r->buf) { const char *p = (const char *)r->buf; std::string w; for (; *p; ++p) if (p[0] == '/' && p[1] == '/') { while (p[1] && p[1] != '\n') ++p; } else if ((u8)*p > 32) w += *p; else if (!w.empty()) F.push_back(w), w.clear(); if (!w.empty()) F.push_back(w); } }
    fprintf(stderr, "%zu functions\n", F.size());
    for (Zone *z : Z) for (auto &x : z->assets) if (x.type == 0x16) { const Menu *m = (Menu *)x.p; if (!m->w.name || *m->w.name == ',') continue; if (n < 3) printf("%s (%d)\n", m->w.name, m->items); else if (!strcmp(a[2], "all") || !strcasecmp(a[2], m->w.name)) menu(m); }
}
