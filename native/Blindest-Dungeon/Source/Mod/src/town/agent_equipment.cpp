// ID-based equipment for the local agent; no drag, mouse coordinates or key input.
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "internal.h"
static const uintptr_t AGENT_ROSTER_HERO_GUID_OFF = 0x130c;

static uintptr_t realmSystem(uintptr_t base) {
    uintptr_t campaign = 0;
    return safeReadPtr(base + RES_CAMPAIGN_RVA, &campaign) && campaign > 0x10000
        ? campaign + 0xe88 : 0;
}
static bool equipmentContext(uintptr_t base) {
    AxContext c = currentAxContext();
    return axGameBuild() == AX_BUILD_STEAM && !riInCircus(base) && resTownRoot(base) &&
        (c == AX_TOWNMAP || c == AX_EMBARK || c == AX_PROVISION);
}
static bool strictVector(uintptr_t sys, uintptr_t* beg, int* count) {
    uintptr_t end = 0;
    return sys && invItemVectorAt(sys, beg, count) &&
        safeReadPtr(sys + INV_ITEMS_END_OFF, &end) &&
        end >= *beg && (end - *beg) == (uintptr_t)*count * ITEM_STRIDE;
}
static bool itemMatches(uintptr_t base, uintptr_t item, const char* wanted, uint32_t* count) {
    char type[64] = {0}, id[64] = {0}, key[192] = {0}, name[256] = {0};
    if (!safeReadU32(item + ITEM_AMOUNT_OFF, count)) return false;
    invItemName(base, item, type, id, key, name);
    return *count > 0 && !strcmp(type, "trinket") && !strcmp(id, wanted);
}
static void clean(char* s) {
    for (; *s; ++s) if (*s == '"') *s = '\''; else if (*s == '\n' || *s == '\r') *s = ' ';
}

void riAgentInspect(uintptr_t base) {
    if (!resTownRoot(base) || riInCircus(base)) return;
    uintptr_t beg = 0; int slots = 0;
    if (!strictVector(realmSystem(base), &beg, &slots)) {
        logLine("agent-equipment: unavailable reason=realm inventory unreadable"); return;
    }
    logLine("agent-equipment: begin native_control=%d", equipmentContext(base) ? 1 : 0);
    int items = 0;
    for (int i = 0; i < slots; ++i) {
        uintptr_t item = beg + (uintptr_t)i * ITEM_STRIDE; uint32_t amount = 0;
        if (!safeReadU32(item + ITEM_AMOUNT_OFF, &amount)) return; // No completion on partial read.
        if ((int32_t)amount <= 0) continue;
        char type[64] = {0}, id[64] = {0}, key[192] = {0}, name[256] = {0}, effects[768] = {0}, cls[256] = {0};
        invItemName(base, item, type, id, key, name);
        if (strcmp(type, "trinket") || !id[0]) return;
        bldTrinketEffects(base, item, effects, sizeof effects, false);
        uintptr_t rec = bldTrinketRecord(base, item);
        if (rec) bldTrinketClassReq(base, rec, cls, sizeof cls, false);
        clean(id); clean(name); clean(effects); clean(cls);
        logLine("agent-equipment: item slot=%d amount=%u id=\"%s\" name=\"%s\" effects=\"%s\" class=\"%s\"",
                i, amount, id, name, effects, cls);
        ++items;
    }
    logLine("agent-equipment: end items=%d", items);
}

// Inventory::System::TryAddItemToSlot(sys, slot, source) consumes source using
// game-owned copy/destruction and emits the inventory update. Never memcpy stacks.
// Steam: 0x5d3c60; stat refresh: 0x47ca10. Both verified in the supported PE.
static bool transfer(uintptr_t base, uintptr_t sys, int slot, uintptr_t source, uintptr_t hero,
                     uintptr_t realm, int realmCount) {
    __try {
        int result = ((int (*)(void*, uint32_t, void*))(base + 0x5d3c60))((void*)sys, (uint32_t)slot, (void*)source);
        if (!(result & 3) || (result & 4)) return false;
        // Source vector is unchanged; recompute its occupied count, as the drag
        // completion path does after decrementing the consumed source stack.
        uintptr_t beg = 0; int n = 0;
        if (!strictVector(realm, &beg, &n) || n != realmCount) return false;
        uint32_t occupied = 0;
        for (int i = 0; i < n; ++i) {
            uint32_t amount = 0;
            if (!safeReadU32(beg + (uintptr_t)i * ITEM_STRIDE + ITEM_AMOUNT_OFF, &amount)) return false;
            if ((int32_t)amount > 0) ++occupied;
        }
        if (!safeWriteU32(realm + 0x24, occupied)) return false;
        ((void (*)(void*))(base + 0x47ca10))((void*)hero);
        // Match the unequip lambda's roster/UI dirty notifications. This also
        // preserves ownership when town serialization runs after equipping.
        uintptr_t campaign = 0, rows = 0, end = 0; uint32_t guid = 0;
        if (!safeReadPtr(base + RES_CAMPAIGN_RVA, &campaign) ||
            !safeReadPtr(campaign + 0x20, &rows) || !safeReadPtr(campaign + 0x28, &end) ||
            !safeReadU32(hero + AGENT_ROSTER_HERO_GUID_OFF, &guid) || rows <= 0x10000 ||
            end < rows || (end - rows) % 8 || (end - rows) / 8 > 1024) return false;
        bool found = false;
        for (uintptr_t at = rows; at < end; at += 8) {
            uintptr_t entry = 0; uint32_t entryGuid = 0;
            if (!safeReadPtr(at, &entry) || !safeReadU32(entry, &entryGuid)) return false;
            if (entryGuid == guid) {
                if (found || !safeWriteU8(entry + 0x15bc, 1)) return false;
                found = true;
            }
        }
        if (!found) return false;
        ((void (*)(void*, int))(base + 0x57be70))((void*)campaign, 0);
        ((void (*)(void*))(base + 0x55dda0))((void*)(campaign + 0xe50));
        ((void (*)(void*))(base + 0x3cf740))((void*)(base + 0x2a5bb40));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool unequip(uintptr_t base, uintptr_t hero, int slot) {
    struct { uintptr_t vft, pad, hero; } closure = {0, 0, hero}; uint32_t index = (uint32_t)slot;
    __try {
        ((void (*)(void*, uint32_t*))(base + CS_TRK_UNEQUIP_RVA))(&closure, &index);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool reject(const char* why) { logLine("agent-equipment: rejected reason=%s", why); return false; }

bool riAgentEquip(uintptr_t base, uint32_t guid, int slot, int realmSlot, const char* id) {
    if (!equipmentContext(base)) return reject("unsupported game build or blocked context");
    bool available = false; uintptr_t hero = partyAgentHeroGuid(base, guid, &available);
    uintptr_t realm = realmSystem(base), beg = 0, worn = 0; int n = 0, wn = 0;
    if (!hero || !available || slot < 0 || slot >= TRINKET_SLOT_COUNT ||
        !strictVector(realm, &beg, &n) || realmSlot < 0 || realmSlot >= n ||
        !strictVector(hero + HERO_TRINKET_SYSTEM_OFF, &worn, &wn) || wn != TRINKET_SLOT_COUNT)
        return reject("hero identity or inventory bounds unverified");
    uint32_t amount = 0; uintptr_t source = beg + (uintptr_t)realmSlot * ITEM_STRIDE;
    if (!itemMatches(base, source, id, &amount) || amount != 1)
        return reject("stock identity changed or unsupported stacked trinket");
    bool sure = false;
    if (!bldTrinketFitsHero(base, source, hero, &sure) || !sure) return reject("class requirement incompatible or unknown");
    for (int i = 0; i < wn; ++i) {
        uint32_t a = 0;
        if (!safeReadU32(worn + (uintptr_t)i * ITEM_STRIDE + ITEM_AMOUNT_OFF, &a)) return reject("equipped slots unreadable");
        if (i == slot && a) return reject("implicit replacement refused");
        if (a && itemMatches(base, worn + (uintptr_t)i * ITEM_STRIDE, id, &a)) return reject("duplicate trinket on hero refused");
    }
    if (!transfer(base, hero + HERO_TRINKET_SYSTEM_OFF, slot, source, hero, realm, n)) {
        logLine("agent-equipment: outcome_unknown reason=internal transfer or refresh failed; inspect before retry");
        return true; // May already have moved: do not report safely rejected.
    }
    partyAgentInspect(base); riAgentInspect(base);
    return true;
}
bool riAgentUnequip(uintptr_t base, uint32_t guid, int slot, const char* id) {
    if (!equipmentContext(base)) return reject("unsupported game build or blocked context");
    bool available = false; uintptr_t hero = partyAgentHeroGuid(base, guid, &available), beg = 0, stock = 0;
    int n = 0, sn = 0; uint32_t amount = 0;
    if (!hero || !available || slot < 0 || slot >= TRINKET_SLOT_COUNT ||
        !strictVector(hero + HERO_TRINKET_SYSTEM_OFF, &beg, &n) || n != TRINKET_SLOT_COUNT ||
        !itemMatches(base, beg + (uintptr_t)slot * ITEM_STRIDE, id, &amount) || amount != 1 ||
        !strictVector(realmSystem(base), &stock, &sn)) return reject("equipped identity or inventory bounds unverified");
    bool space = false;
    for (int i = 0; i < sn; ++i) {
        if (!safeReadU32(stock + (uintptr_t)i * ITEM_STRIDE + ITEM_AMOUNT_OFF, &amount)) return reject("realm inventory unreadable");
        if (!amount) space = true;
    }
    if (!space) return reject("realm inventory has no verified empty slot");
    if (!unequip(base, hero, slot)) {
        logLine("agent-equipment: outcome_unknown reason=unequip failed; inspect before retry"); return true;
    }
    partyAgentInspect(base); riAgentInspect(base);
    return true;
}
