// Included by plugin.c. Guest addresses are relative to the loaded MHGU main.
typedef uint32_t Addr;
typedef Addr (*Loader)(Addr, Addr, const char *, unsigned);
typedef void (*Unary)(Addr);
typedef void (*OpenWindow)(Addr, unsigned, unsigned, unsigned, unsigned);
#define SLOT(offset) word(base + (offset))
#define U8(p) (*(volatile uint8_t *)(p))
#define U16(p) (*(volatile uint16_t *)(p))
#define PTR(p) (*(volatile Addr *)(p))
#define FLOAT(p) (*(volatile float *)(p))
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

enum {
    WINDOWS = 0x1899458, RESOURCES = 0x2126A64, KITCHEN = 0x1858978, SKILL = 0x1896C20,
    HUD = 0x150, QUEST_MENU = 0x154, WINDOW = 0x15C, TABLES = 0x1E4,
    EQUIP = 0x13C4, HP = 0x13D6, RED = 0x13DA, TOP = 0x13DE, STAMINA = 0x13E0,
    OPEN = 0x55E4F8, RELEASE = 0x887660, GMD_TYPE = 0xB84140,
    SHOW = 0x56DF00, HIDE = 0x56E04C, CLEAR_HELP = 0x65D464,
    VILLAGE = 0x18979F0, PHASE = 0x1E0, REQUEST = 0x1E4,
    RECALC = 0x26FC24, HAS_SKILL = 0x2864D4,
    POUCH = 0x18584B8, SELECTED = 0x3298, BBQ = 44, PORTABLE = 1719,
    LANGUAGE = 0xA5, ENGLISH = 1, SPANISH = 3, WAIT = 35
};

static bool interactive, grill_hooks;
static bool canteen_compatible(void) {
    static const unsigned signatures[][3] = {
        {OPEN, 0xE92D4830, 0xE24DD010}, {0x730C2C, 0xE92D4830, 0xE1A02001},
        {RELEASE, 0xE1A01000, 0xE59F0010}, {GMD_TYPE, 0xE59F0004, 0xE79F0000},
        {SHOW, 0xE92D4070, 0xE24DD018}, {HIDE, 0xE92D4070, 0xE24DD018},
        {CLEAR_HELP, 0xE92D4830, 0xE59F008C}, {RECALC, 0xE92D48F0, 0xE24DD008},
        {HAS_SKILL, 0xE30123C4, 0xE7900002}, {0xE1DBC, 0xE3550000, 0x11D500D4},
        {0xE1E7C, 0xE3520000, 0x0A000007}, {0x2A43D4, 0xE30153D8, 0xE1A07004},
        {0x3DEF38, 0xEA1FAF76, 0xEA0F4120}, {0xBCAD18, 0xE92D4FF0, 0xE24DD054},
        {0x50ADFC, 0xE5D02384, 0xE3520000}, {0x50AE08, 0x158021E0, 0x158011E4},
        {0x1A5A4C, 0xE3A01001, 0xEB0D94E9}
    };
    for (unsigned i=0; i<COUNT(signatures); ++i) {
        const unsigned *s = signatures[i];
        if (SLOT(s[0]) != s[1] || SLOT(s[0]+4) != s[2]) return false;
    }
    return SLOT(0x1838FC0)==base+VILLAGE;
}

// The game stores localized message bundles separately from kitchen data.
typedef struct {
    const char *archive;
    const char *messages[5];
    const char *title, *cook, *eat;
} Locale;
static const unsigned slots[] = {2, 3, 4, 15, 19};
static const Locale english = {
    "eng\\arc\\village\\common_eng",
    {"eng\\table\\LobbyMsg_eng", "eng\\table\\LobbyMenuMsg_eng",
     "eng\\table\\LbHelp_eng", "eng\\table\\ItemShop_eng", "eng\\table\\Kitchen_eng"},
    "BBQ Spit", "Cook Meat", "Eat"
};
#include "locales/es.inc"
static const Locale *locale(Addr sys) {
    if (!valid(sys)) return 0;
    switch (U8(sys+LANGUAGE)) {
        case ENGLISH: return &english;
        case SPANISH: return &spanish;
        default: return 0;
    }
}
static const struct { unsigned type; const char *path; } tables[] = {
    {0x1858800, "table\\kitchenListMenu"}, {0x1858860, "table\\kitchenListSkillSet"},
    {0x1858840, "table\\kitchenListSkillRandom"}, {0x1858820, "table\\kitchenListSkillAlcohol"},
    {0x18587E0, "table\\kitchenListGrillItem"}, {0x18588A8, "table\\kitchenListSuccessTable1"},
    {0x18588F0, "table\\kitchenListSuccessTable2"}, {0x1858938, "table\\kitchenListSuccessTable3"}
};

typedef struct {
    Addr system, mgr, hunter, kitchen, equip, food, hud, bank;
    const Locale *lang;
    Addr archive, labels[COUNT(slots)], data[COUNT(tables)], window, hidden[64];
    Addr village;
    unsigned wait, phase, request, index, area, grill;
    bool published, applied, detached;
} Service;
static Service svc;
static Addr bank_address(void) {
    Addr msg = (Addr)forge_singleton_getInstanceByName("sMessage");
    if (!valid(msg) || !valid(word(msg+0x5C))) return 0;
    Addr desc = word(word(msg+0x5C)+4);
    return valid(desc) && word(desc+4)==42 ? word(desc) : 0;
}

static Addr hunter_in_area(Addr sys, unsigned area) {
    if (!locale(sys) || word(sys+MODE)!=5) return 0;
    unsigned index = word(sys+LOCAL_INDEX);
    Addr players = SLOT(PLAYERS);
    if (!valid(players) || index>=4) return 0;
    Addr h = word(players+HUNTERS+index*4);
    for (unsigned i=0; i<4; ++i)
        if (i!=index && word(players+HUNTERS+i*4)==h) return 0;
    if (!valid(h) || area>=0xff || U8(h+AREA)!=area || (word(h+0x13CC)&9)!=1 ||
        !U16(h+HP) || U16(h+HP)>U16(h+MAX_HP) || U16(h+MAX_HP)>150 ||
        !(FLOAT(h+MAX_STAMINA)>=150 && FLOAT(h+MAX_STAMINA)<=900)) return 0;
    return h;
}

// Local item bar (+0x2F7F38) and sItemPouch (+0x19C070). Never change
// the selection or consume an item. Y remains entirely under game control.
static unsigned grill_selected(Addr h) {
    if (!h || SLOT(0x183A828)!=base+POUCH || SLOT(0x19C070)!=0xE0880105 ||
        SLOT(0x19C074)!=0xE1D011FC || SLOT(0x19C080)!=0xE1D011BA) return 0;
    unsigned slot=U16(h+SELECTED);
    Addr pouch=SLOT(POUCH);
    if (slot>=40 || !valid(pouch)) return 0;
    Addr item=pouch+0x1A+4*slot;
    unsigned id=U16(item);
    if ((id!=BBQ && id!=PORTABLE) || (int16_t)U16(item+2)<=0) return 0;
    return id;
}

static bool linked(Addr h, Addr eq, Addr food) {
    return valid(eq) && word(h+EQUIP)==eq && word(eq+0x50C)==h &&
        (U8(eq+0x504)&4) && word(eq+0x510)==food && valid(SLOT(SKILL)) &&
        SLOT(SKILL)+0x1C==food;
}

// Only hide panels that were actually visible. Recheck the child list before showing them.
static void panels(bool hide) {
    Addr hud = svc.hud;
    if (word(svc.mgr+HUD)!=hud) return;
    unsigned n = word(hud+0x30);
    Addr list = word(hud+0x34);
    if (!valid(list) || n>COUNT(svc.hidden)) return;
    for (unsigned i=0; i<n; ++i) {
        Addr panel = word(list+i*4);
        if (!valid(panel)) continue;
        if (hide && U8(panel+0x18)) {
            svc.hidden[i] = panel;
            ((Unary)(base+HIDE))(panel);
        } else if (!hide && svc.hidden[i]==panel && !U8(panel+0x18)) {
            ((Unary)(base+SHOW))(panel);
        }
    }
}

static bool acquire(void) {
    Addr res = SLOT(RESOURCES);
    if (!valid(res) || !valid(word(res))) return false;
    Addr fn = word(word(res)+0x30);
    if (fn!=base+0x3DEF38) return false;
    Loader load = (Loader)fn;
    // +0xBCB024 and +0xBCB04C are independent requests. Only acquire the
    // synchronous reference so that the village can load its own archive later.
    svc.archive = load(res, base+0x2124DF0, svc.lang->archive, 1);
    if (!valid(svc.archive)) return false;
    Addr type = ((Addr (*)(void))(base+GMD_TYPE))();
    if (!valid(type)) return false;
    for (unsigned i=0; i<COUNT(slots); ++i) {
        Addr r = load(res, type, svc.lang->messages[i], 1);
        svc.labels[i] = r;
        if (!valid(r) || !word(r+0x88)) return false;
    }
    for (unsigned i=0; i<COUNT(tables); ++i) {
        svc.data[i] = load(res, base+tables[i].type, tables[i].path, 1);
        if (!valid(svc.data[i])) return false;
    }
    return word(svc.data[0]+0x64)==99;
}

static bool free_slots(void) {
    for (unsigned i=0; i<COUNT(slots); ++i)
        if (word(svc.bank+4*slots[i])) return false;
    for (unsigned i=0; i<COUNT(tables); ++i)
        if (word(svc.kitchen+TABLES+4*i)) return false;
    return true;
}

static void detach_ui(void) {
    if (svc.detached) return;
    svc.detached=true;
    bool mgr = SLOT(WINDOWS)==svc.mgr;
    // sKitchen asks sVillage to change scenes even inside a quest. Undo
    // only those specific requests, after the kitchen destructor has run.
    if (svc.window && SLOT(VILLAGE)==svc.village && SLOT(SYSTEM)==svc.system &&
        word(svc.system+MODE)==5 && word(svc.village+PHASE)==2) {
        unsigned req=word(svc.village+REQUEST);
        if (req==1 || req==0x16 || req==0x1B) {
            PTR(svc.village+REQUEST)=svc.request;
            PTR(svc.village+PHASE)=svc.phase;
        }
    }
    if (mgr && svc.window) {
        panels(false);
        if (!word(svc.mgr+WINDOW)) ((void (*)(void))(base+CLEAR_HELP))();
    }
    if (mgr && U8(svc.mgr+0x1A2)==1) U8(svc.mgr+0x1A2)=0;
    if (SLOT(SYSTEM)==svc.system && U8(svc.system+0xA0)==1) U8(svc.system+0xA0)=0;
    svc.window=0;
}

static void finish(void) {
    detach_ui();
    Unary release = (Unary)(base+RELEASE);
    bool bank = svc.published && bank_address()==svc.bank;
    for (unsigned i=0; i<COUNT(slots); ++i) {
        Addr slot = svc.bank+4*slots[i], r = svc.labels[i];
        if (!valid(r)) continue;
        if (bank && word(slot)==r) PTR(slot)=0;
        release(r);
    }
    for (unsigned i=0; i<COUNT(tables); ++i) {
        Addr slot = svc.kitchen+TABLES+4*i, r = svc.data[i];
        if (!valid(r)) continue;
        if (svc.published) {
            if (SLOT(KITCHEN)!=svc.kitchen || word(slot)!=r) continue;
            PTR(slot)=0;
        }
        release(r);
    }
    if (valid(svc.archive)) {
        release(svc.archive);
    }
    // Avoid pulling compiler-rt's memset into the freestanding NRO.
    for (unsigned i=0; i<sizeof svc; ++i) U8((Addr)&svc+i)=0;
}

// +0x2A4324 also resets timers, fills both gauges and may clear the meal after a
// cart. Recalculate the equipment instead and transfer only the newly earned gain.
static void apply_meal(void) {
    Addr h=svc.hunter, eq=svc.equip, food=svc.food;
    if (svc.applied || !U8(svc.kitchen+0x1F)) return;
    svc.applied = true;
    unsigned hp=U16(h+MAX_HP), bonus=U8(food+4), energy=U8(food+5);
    float stamina=FLOAT(h+MAX_STAMINA);
    ((Unary)(base+RECALC))(eq);
    unsigned target=U16(eq+0x338), endurance=U16(eq+0x33A);
    unsigned gain = target>hp ? target-hp : 0;
    if (gain>bonus) gain=bonus;
    float extra = endurance>stamina ? endurance-stamina : 0;
    if (extra>energy*6) extra=energy*6;
    if (gain && hp+gain<=150) {
        U16(h+HP)+=gain;
        U16(h+MAX_HP)=hp+gain;
        U16(h+RED)+=gain;
        U16(h+TOP)+=gain;
    }
    if (extra>0 && stamina+extra<=900) {
        FLOAT(h+STAMINA)+=extra;
        FLOAT(h+MAX_STAMINA)=stamina+extra;
    }
    unsigned active=0;
    for (unsigned i=0; i<3; ++i) {
        unsigned id=U8(food+13+i);
        if (id && ((unsigned (*)(Addr,unsigned))(base+HAS_SKILL))(h,id)) ++active;
    }
    forge_log(INFO, "[grill-x-eat] applied HP=%u->%u stamina=%u->%u activeSkills=%u",
              hp,U16(h+MAX_HP),(unsigned)stamina,(unsigned)FLOAT(h+MAX_STAMINA),active);
}

static void blocked(const char *reason) {
    forge_log(INFO, "[grill-x-eat] blocked: %s",reason);
}

static void begin(unsigned area, unsigned grill) {
    Addr sys=SLOT(SYSTEM), mgr=SLOT(WINDOWS), k=SLOT(KITCHEN), h=hunter_in_area(sys,area);
    if (!h) {
        if (!valid(sys)) { blocked("system unavailable"); return; }
        forge_log(INFO,"[grill-x-eat] blocked: hunter mode=%u slot=%u language=%u",
                  word(sys+MODE),word(sys+LOCAL_INDEX),U8(sys+0xA5));
        return;
    }
    if (!grill || grill_selected(h)!=grill) return;
    if (!valid(mgr) || !valid(k) || !valid(SLOT(SKILL))) { blocked("missing manager"); return; }
    if (U8(sys+0xA0) || U8(mgr+0x1A2) || U8(k+0x1C)) { blocked("input locked"); return; }
    if (word(mgr+WINDOW) || word(mgr+0x160) || word(mgr+0x16C) || word(mgr+0x178)) {
        blocked("window active"); return;
    }
    Addr hud=word(mgr+HUD), menu=word(mgr+QUEST_MENU), eq=word(h+EQUIP), food=SLOT(SKILL)+0x1C;
    if (!valid(hud) || !valid(menu) || word(menu+0x38)!=1) { blocked("HUD or menu busy"); return; }
    if (!linked(h,eq,food)) { blocked("equipment link"); return; }
    Addr bank=bank_address();
    if (!valid(bank) || !valid(SLOT(VILLAGE))) { blocked("messages or village unavailable"); return; }
    svc.village=SLOT(VILLAGE);
    svc.phase=word(svc.village+PHASE);
    svc.request=word(svc.village+REQUEST);
    // 1 = quick departure, 8 = quest poster, 7 = waiting guest.
    if ((svc.phase!=1 && svc.phase!=8 && svc.phase!=7) || svc.request!=0x20) {
        forge_log(INFO,"[grill-x-eat] blocked: village phase=%u request=%u",svc.phase,svc.request);
        return;
    }
    svc.lang=locale(sys);
    svc.index=word(sys+LOCAL_INDEX);
    svc.area=area;
    svc.grill=grill;
    svc.system=sys; svc.mgr=mgr; svc.kitchen=k; svc.hunter=h;
    svc.food=food; svc.equip=eq; svc.hud=hud; svc.bank=bank;
    if (!free_slots()) { svc.system=0; blocked("kitchen slots occupied"); return; }
    // Same lock flags as the camp courier. Leave its NPC and quest state alone.
    U8(sys+0xA0)=1;
    U8(mgr+0x1A2)=1;
    if (!acquire()) {
        forge_log(WARN, "[grill-x-eat] kitchen resources unavailable");
        finish();
        return;
    }
    svc.wait=WAIT-2;
    forge_log(INFO, "[grill-x-eat] loading kitchen slot=%u phase=%u map=%u",svc.index,svc.phase,U8(sys+0x48));
}

static void update_canteen(void) {
    if (!svc.system) return;
    // Keep borrowed resources until the native window detaches.
    bool owner = SLOT(WINDOWS)==svc.mgr && SLOT(KITCHEN)==svc.kitchen;
    bool showing = owner && svc.window && word(svc.mgr+WINDOW)==svc.window;
    if (!showing && (!owner || SLOT(SYSTEM)!=svc.system || word(svc.system+LOCAL_INDEX)!=svc.index ||
        hunter_in_area(svc.system,svc.area)!=svc.hunter || !linked(svc.hunter,svc.equip,svc.food))) {
        forge_log(WARN, "[grill-x-eat] context changed");
        finish();
        return;
    }
    if (!svc.window) {
        if (++svc.wait<WAIT) return;
        if ((locale(svc.system)!=svc.lang || grill_selected(svc.hunter)!=svc.grill) ||
            word(svc.mgr+WINDOW) || bank_address()!=svc.bank || !free_slots() ||
            SLOT(VILLAGE)!=svc.village || word(svc.village+PHASE)!=svc.phase ||
            word(svc.village+REQUEST)!=svc.request) {
            blocked("kitchen state changed");
            finish();
            return;
        }
        for (unsigned i=0; i<COUNT(slots); ++i)
            PTR(svc.bank+4*slots[i])=svc.labels[i];
        for (unsigned i=0; i<COUNT(tables); ++i)
            PTR(svc.kitchen+TABLES+4*i)=svc.data[i];
        svc.published=true;
        ((OpenWindow)(base+OPEN))(svc.mgr,6,0,0,6);
        svc.window=word(svc.mgr+WINDOW);
        if (!valid(svc.window)) { blocked("window creation failed"); finish(); return; }
        forge_log(INFO, "[grill-x-eat] opened kitchen");
    }
    if (word(svc.mgr+WINDOW)==svc.window) panels(true);
    else {
        // The manager detaches the window a frame before +0x1A5A04.
        if (U8(svc.kitchen+0x1C) && ++svc.wait<WAIT+60) return;
        forge_log(INFO, "[grill-x-eat] closed meal=%u",svc.applied);
        finish();
    }
}
