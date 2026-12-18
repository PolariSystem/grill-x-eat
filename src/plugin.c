// grill-x-eat, MHGU 1.4.0. Forge plugin and passive telemetry.
#include "forge.h"
#include <stdbool.h>

enum {
    SYSTEM = 0x188CA48, PLAYERS = 0x1885B58, // main-relative BSS slots
    MODE = 0x1C, LOCAL_INDEX = 0x30, HUNTERS = 0x1C,
    AREA = 0x1054, MAX_HP = 0x13D8, MAX_STAMINA = 0x13E4,
    SAMPLE_INTERVAL = 12
};

static uint32_t base;
static unsigned countdown;

static inline uint32_t word(uint32_t p) { return *(const volatile uint32_t *)p; }
static bool valid(uint32_t p) {
    // Reject null, misalignment and wraparound.
    return p >= 0x10000 && p <= 0xFFFFDFFF && !(p & 3);
}

static bool compatible(uint32_t b) {
    // Two entry words for each accessor plus the slot read and mode mask.
    return valid(b) && b <= UINT32_MAX - 0x2126A64 &&
           word(b + 0x3F8634) == 0xE590001C && word(b + 0x3F8638) == 0xE2400005 &&
           word(b + 0x3F864C) == 0xE3A0100B &&
           word(b + 0x3F8398) == 0xE5900030 && word(b + 0x3F839C) == 0xE12FFF1E &&
           word(b + 0x276278) == 0xE92D4010 && word(b + 0x27627C) == 0xE1A04000 &&
           word(b + 0x276294) == 0xE590001C &&
           word(b + 0x1838BB4) == b + SYSTEM && word(b + 0x1838D80) == b + PLAYERS;
}

// MHGU 1.4.0. Read only, re-resolve the two live singletons on each sample.
typedef struct {
    unsigned tables, menu, eaten, dish, hp, stamina, skills;
} Meal;

static bool meal_supported;
static Meal previous_meal;
static bool have_meal;

static void init_meal_probe(uint32_t b) {
    have_meal = false;
    meal_supported = b &&
        word(b+0x18391C4) == b+0x1858978 && word(b+0x1838BC4) == b+0x1896C20 &&
        word(b+0x1A5D5C) == 0xE92D47F0 && word(b+0x1A5D78) == 0xE5CA001F &&
        word(b+0x1A5D7C) == 0xE5CA5021 && word(b+0x1A5DF8) == 0xE5C74005 &&
        word(b+0x1A5DAC) == 0xE5C70004 &&
        word(b+0x4D31AC) == 0xE280001C && word(b+0x4D31B0) == 0xE12FFF1E &&
        word(b+0x1A52E8) == 0xE58401E4 && word(b+0x1A53CC) == 0xE5840200;
    if (b && !meal_supported)
        forge_log(WARN, "[grill-x-eat] meal probe disabled: incompatible signatures");
}

static unsigned byte_at(uint32_t addr) {
    return *(const volatile uint8_t *)addr;
}

static void sample_meal(uint32_t kitchen) {
    if (!meal_supported) return;
    if (!valid(kitchen) || word(base+0x1858978) != kitchen) {
        have_meal = false;
        return;
    }
    Meal m = {0};
    for (unsigned i=0; i<8; i++)
        if (valid(word(kitchen+0x1E4+4*i))) m.tables |= 1u<<i;
    m.menu = byte_at(kitchen+0x1C);
    m.eaten = byte_at(kitchen+0x1F);
    m.dish = byte_at(kitchen+0x21); // 255 = no dish in the observed village state
    uint32_t skill = (uint32_t)forge_singleton_getInstanceByName("sSkill");
    if (valid(skill) && word(base+0x1896C20) == skill) {
        uint32_t food = skill+0x1C;
        m.hp = byte_at(food+4);
        m.stamina = byte_at(food+5);
        m.skills = byte_at(food+13) | (byte_at(food+14)<<8) | (byte_at(food+15)<<16);
    } else {
        m.hp = m.stamina = 256; // unavailable, outside the byte range
    }
    if (have_meal && m.tables == previous_meal.tables && m.menu == previous_meal.menu &&
        m.eaten == previous_meal.eaten && m.dish == previous_meal.dish &&
        m.hp == previous_meal.hp && m.stamina == previous_meal.stamina &&
        m.skills == previous_meal.skills) return;
    previous_meal = m;
    have_meal = true;
    forge_log(INFO, "[grill-x-eat] MEAL tables=0x%x menu=%u eaten=%u dish=%u hpBonus=%u staminaBonus=%u skills=%u,%u,%u",
              m.tables, m.menu, m.eaten, m.dish, m.hp, m.stamina,
              m.skills&255, (m.skills>>8)&255, m.skills>>16);
}

typedef enum { UNKNOWN, OUTSIDE, LOADING, CAMP, FIELD } Place;
typedef struct {
    Place place;
    unsigned mode, area, hp, stamina, kitchen, past;
} Sample;
static Sample last, candidate;
static bool pending, reported;

static Sample observe(void) {
    Sample s = {0};
    uint32_t kitchen = (uint32_t)forge_singleton_getInstanceByName("sKitchen");
    s.kitchen = kitchen != 0;
    sample_meal(kitchen);
    s.past = forge_singleton_getInstanceByName("sPastKitchen") != 0;
    uint32_t system = word(base + SYSTEM);
    if (!valid(system)) return s;
    s.mode = word(system + MODE);
    // main+0x3F8634 tests mask 0b1011 at (mode - 5), bounded to 0..3.
    if (s.mode != 5 && s.mode != 6 && s.mode != 8) {
        s.place = OUTSIDE;
        return s;
    }
    s.place = LOADING;
    uint32_t players = word(base + PLAYERS), index = word(system + LOCAL_INDEX);
    if (!valid(players) || index >= 4) return s;
    uint32_t hunter = word(players + HUNTERS + index * 4);
    if (!valid(hunter)) return s;
    unsigned area = *(const volatile uint8_t *)(hunter + AREA);
    unsigned hp = *(const volatile uint16_t *)(hunter + MAX_HP);
    float stamina = *(const volatile float *)(hunter + MAX_STAMINA);
    // During transitions even an allocated player may still be uninitialized.
    if (area == 0xff || !hp || hp > 999 || !(stamina >= 1 && stamina <= 9999)) return s;
    s.place = area ? FIELD : CAMP;
    s.area = area;
    s.hp = hp;
    s.stamina = (unsigned)stamina;
    return s;
}

static bool same(Sample a, Sample b) {
    return a.place == b.place && a.mode == b.mode && a.area == b.area && a.hp == b.hp &&
           a.stamina == b.stamina && a.kitchen == b.kitchen && a.past == b.past;
}

#include "canteen.inc"
#include "grill.inc"

EXPORT void forge_onLoad(ForgePluginInfo *info) {
    if (!info) return;
    info->major = 2;
    info->minor = info->patch = 0;
    static const char name[] = "grill-x-eat 1.2.0";
    for (unsigned i = 0; i < sizeof info->name; i++)
        info->name[i] = i < sizeof name ? name[i] : 0;
}

EXPORT void forge_onInit(void) {
    uint32_t b = forge_mem_getMainTextAddr();
    base = compatible(b) ? b : 0;
    countdown = 0;
    pending = reported = false;
    init_meal_probe(base);
    interactive = meal_supported && canteen_compatible();
    if (interactive) init_grill();
    if (base) forge_log(INFO, "[grill-x-eat] 1.2.0 ready, interactive=%u", interactive);
    else forge_log(WARN, "[grill-x-eat] disabled: MHGU 1.4.0 signature mismatch");
}

EXPORT void forge_onUpdate(float dt) {
    (void)dt;
    if (!base) return;
    if (grill_hooks && !update_grill()) update_canteen();
    if (countdown) { --countdown; return; }
    countdown = SAMPLE_INTERVAL - 1;
    Sample s = observe();
    if (!pending || !same(s, candidate)) {
        candidate = s;
        pending = true;
        return;
    }
    if (reported && same(s, last)) return;
    last = s;
    reported = true;
    const char *name = s.place == CAMP ? "CAMP" : s.place == FIELD ? "FIELD" :
                       s.place == LOADING ? "LOADING" : s.place == OUTSIDE ? "OUTSIDE" : "UNKNOWN";
    if (s.place == FIELD || s.place == CAMP)
        forge_log(INFO, "[grill-x-eat] %s mode=%u area=%u kitchen=%u past=%u maxHP=%u maxStamina=%u",
                  name, s.mode, s.area, s.kitchen, s.past, s.hp, s.stamina);
    else
        forge_log(INFO, "[grill-x-eat] %s mode=%u kitchen=%u past=%u",
                  name, s.mode, s.kitchen, s.past);
}
