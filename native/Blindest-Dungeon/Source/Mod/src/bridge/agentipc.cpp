// bridge/agentipc.cpp -- opt-in local command transport for DD1 Agent Bridge.

#include <windows.h>
#include <sddl.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cctype>
#include "internal.h"

enum AgentCommandKind {
    AGENT_KEY_PRESS = 1,
    AGENT_CLICK_ELEMENT = 2,
    AGENT_INSPECT_STATE = 3,
    AGENT_INSPECT_MAP = 4,
    AGENT_DISARM_TRAP = 5,
    AGENT_CONSOLIDATE_INVENTORY = 6,
    AGENT_COMMIT_ITEM_TARGET = 7,
    AGENT_COMMIT_COMBAT_TARGET = 8,
    AGENT_ACTIVATE_COMBAT_SKILL = 9,
    AGENT_COMMIT_CAMP_TARGET = 10,
    AGENT_ASSIGN_PARTY_HERO = 11,
    AGENT_SELECT_QUEST = 12,
    AGENT_BUY_PROVISION = 13,
    AGENT_SELECT_RAID_HERO = 14,
    AGENT_ACTIVATE_EVENT_OPTION = 15,
    AGENT_ACTIVATE_ELEMENT = 16,
    AGENT_SELECT_BUILDING_HERO = 17,
    AGENT_BUY_HERO_UPGRADE = 18,
    AGENT_BUY_TOWN_ITEM = 19,
    AGENT_ASSIGN_TOWN_ACTIVITY = 20,
    AGENT_CANCEL_TOWN_ACTIVITY = 21,
    AGENT_OPEN_BUILDING_UPGRADES = 22,
    AGENT_BUY_BUILDING_UPGRADE = 23,
    AGENT_ASSIGN_CIRCUS_CONTESTANT = 24,
    AGENT_ACTIVATE_CIRCUS_HERO = 25,
    AGENT_PREPARE_TREATMENT = 26,
    AGENT_CHOOSE_TREATMENT = 27,
    AGENT_CONFIRM_TREATMENT = 28,
    AGENT_EQUIP_TRINKET = 29,
    AGENT_UNEQUIP_TRINKET = 30,
};

struct AgentCommand {
    AgentCommandKind kind;
    char commandId[96];
    uint32_t sym;
    uint16_t mod;
    int64_t elementId;
    int32_t propIndex;
    int32_t heroIndex;
    uint32_t targetGuid;
    uint32_t actorGuid;
    int32_t inventorySlot;
    uint32_t expectedAmount;
    char itemKey[192];
    char quirkId[96];
};

static SRWLOCK g_agentQueueLock = SRWLOCK_INIT;
static AgentCommand g_agentQueue[16];
static int g_agentQueueHead = 0;
static int g_agentQueueCount = 0;
static volatile bool g_agentPipeStarted = false;
static char g_agentPipeName[256] = { 0 };

static PSECURITY_DESCRIPTOR currentUserPipeSecurity() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return nullptr;

    DWORD bytes = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || bytes == 0) {
        CloseHandle(token);
        return nullptr;
    }

    BYTE* buffer = (BYTE*)LocalAlloc(LPTR, bytes);
    if (!buffer) {
        CloseHandle(token);
        return nullptr;
    }

    PSECURITY_DESCRIPTOR descriptor = nullptr;
    LPSTR sid = nullptr;
    if (GetTokenInformation(token, TokenUser, buffer, bytes, &bytes)) {
        TOKEN_USER* user = reinterpret_cast<TOKEN_USER*>(buffer);
        if (ConvertSidToStringSidA(user->User.Sid, &sid)) {
            char configuredClient[192] = { 0 };
            DWORD clientLength = GetEnvironmentVariableA(
                "DD1_AGENT_CLIENT_SID", configuredClient, sizeof configuredClient);
            PSID parsedClient = nullptr;
            LPSTR clientSid = nullptr;
            if (clientLength > 0 && clientLength < sizeof configuredClient &&
                ConvertStringSidToSidA(configuredClient, &parsedClient) &&
                IsValidSid(parsedClient)) {
                ConvertSidToStringSidA(parsedClient, &clientSid);
            }

            char sddl[512];
            if (clientSid)
                _snprintf(sddl, sizeof sddl,
                          "D:P(A;;GA;;;%s)(A;;GRGW;;;%s)", sid, clientSid);
            else
                _snprintf(sddl, sizeof sddl, "D:P(A;;GA;;;%s)", sid);
            sddl[sizeof sddl - 1] = 0;
            ConvertStringSecurityDescriptorToSecurityDescriptorA(
                sddl, SDDL_REVISION_1, &descriptor, nullptr);
            if (clientSid) LocalFree(clientSid);
            if (parsedClient) LocalFree(parsedClient);
        }
    }

    if (sid) LocalFree(sid);
    LocalFree(buffer);
    CloseHandle(token);
    return descriptor;
}

static bool jsonString(const char* json, const char* key, char* out, size_t outsz) {
    char needle[96];
    _snprintf(needle, sizeof needle, "\"%s\":\"", key);
    const char* at = strstr(json, needle);
    if (!at) return false;
    at += strlen(needle);
    const char* end = strchr(at, '"');
    if (!end || end == at || (size_t)(end - at) >= outsz) return false;
    memcpy(out, at, (size_t)(end - at));
    out[end - at] = 0;
    return true;
}

static bool jsonU64(const char* json, const char* key, uint64_t* value) {
    char needle[96];
    _snprintf(needle, sizeof needle, "\"%s\":", key);
    const char* at = strstr(json, needle);
    if (!at) return false;
    at += strlen(needle);
    char* end = nullptr;
    while (*at && isspace((unsigned char)*at)) ++at;
    if (*at < '0' || *at > '9') return false;
    errno = 0;
    unsigned long long parsed = _strtoui64(at, &end, 10);
    if (end == at || errno == ERANGE) return false;
    while (*end && isspace((unsigned char)*end)) ++end;
    if (*end != ',' && *end != '}') return false;
    *value = (uint64_t)parsed;
    return true;
}

static bool queueAgentCommand(const AgentCommand& command) {
    bool queued = false;
    AcquireSRWLockExclusive(&g_agentQueueLock);
    if (g_agentQueueCount < (int)(sizeof g_agentQueue / sizeof g_agentQueue[0])) {
        int slot = (g_agentQueueHead + g_agentQueueCount) %
                   (int)(sizeof g_agentQueue / sizeof g_agentQueue[0]);
        g_agentQueue[slot] = command;
        g_agentQueueCount++;
        queued = true;
    }
    ReleaseSRWLockExclusive(&g_agentQueueLock);
    return queued;
}

static bool popAgentCommand(AgentCommand* command) {
    bool found = false;
    AcquireSRWLockExclusive(&g_agentQueueLock);
    if (g_agentQueueCount > 0) {
        *command = g_agentQueue[g_agentQueueHead];
        g_agentQueueHead = (g_agentQueueHead + 1) %
                           (int)(sizeof g_agentQueue / sizeof g_agentQueue[0]);
        g_agentQueueCount--;
        found = true;
    }
    ReleaseSRWLockExclusive(&g_agentQueueLock);
    return found;
}

static bool parseAgentCommand(const char* json, AgentCommand* command,
                              char* reason, size_t reasonsz) {
    if (!jsonString(json, "commandId", command->commandId, sizeof command->commandId)) return false;
    for (const char* at = command->commandId; *at; ++at) {
        if (!isalnum((unsigned char)*at) && *at != '-') {
            _snprintf(reason, reasonsz, "invalid commandId"); return false;
        }
    }
    char kind[80];
    if (!jsonString(json, "kind", kind, sizeof kind)) {
        _snprintf(reason, reasonsz, "missing kind");
        return false;
    }

    if (strcmp(kind, "assign_party_hero") == 0) {
        uint64_t guid = 0, position = 0;
        if (!jsonU64(json, "heroGuid", &guid) || guid == 0 || guid > 0xffffffffull ||
            !jsonU64(json, "position", &position) || position < 1 || position > 4) {
            _snprintf(reason, reasonsz, "invalid hero GUID or party position"); return false;
        }
        command->kind = AGENT_ASSIGN_PARTY_HERO;
        command->actorGuid = (uint32_t)guid; command->heroIndex = (int32_t)position;
        return true;
    }
    if (strcmp(kind, "select_embark_quest") == 0) {
        uint64_t questIndex = 0;
        if (!jsonU64(json, "questIndex", &questIndex) || questIndex > 0x7fffffffull) {
            _snprintf(reason, reasonsz, "missing or invalid questIndex"); return false;
        }
        command->kind = AGENT_SELECT_QUEST;
        command->heroIndex = (int32_t)questIndex;
        return true;
    }
    if (strcmp(kind, "buy_provision") == 0) {
        if (!jsonString(json, "itemKey", command->itemKey, sizeof command->itemKey)) {
            _snprintf(reason, reasonsz, "missing provision ID"); return false;
        }
        command->kind = AGENT_BUY_PROVISION;
        return true;
    }
    if (strcmp(kind, "activate_event_option") == 0) {
        uint64_t optionIndex = 0;
        if (!jsonU64(json, "optionIndex", &optionIndex) || optionIndex > 3) {
            _snprintf(reason, reasonsz, "missing or invalid event option index"); return false;
        }
        command->kind = AGENT_ACTIVATE_EVENT_OPTION;
        command->heroIndex = (int32_t)optionIndex;
        return true;
    }
    if (strcmp(kind, "equip_trinket") == 0 || strcmp(kind, "unequip_trinket") == 0) {
        uint64_t guid = 0, slot = 0, realmSlot = 0;
        if (!jsonU64(json, "heroGuid", &guid) || guid == 0 || guid > 0xffffffffull ||
            !jsonU64(json, "slot", &slot) || slot > 1 ||
            !jsonString(json, "itemId", command->itemKey, sizeof command->itemKey) ||
            strlen(command->itemKey) < 1 || strlen(command->itemKey) > 63) {
            _snprintf(reason, reasonsz, "invalid equipment identity"); return false;
        }
        bool equip = strcmp(kind, "equip_trinket") == 0;
        if (equip && (!jsonU64(json, "inventorySlot", &realmSlot) || realmSlot > 4095)) {
            _snprintf(reason, reasonsz, "invalid realm inventory slot"); return false;
        }
        command->kind = equip ? AGENT_EQUIP_TRINKET : AGENT_UNEQUIP_TRINKET;
        command->actorGuid = (uint32_t)guid; command->heroIndex = (int32_t)slot;
        command->inventorySlot = (int32_t)realmSlot;
        return true;
    }
    if (strcmp(kind, "select_building_hero") == 0) {
        uint64_t guid = 0;
        if (!jsonU64(json, "heroGuid", &guid) || guid == 0 || guid > 0xffffffffull) {
            _snprintf(reason, reasonsz, "invalid heroGuid"); return false;
        }
        command->kind = AGENT_SELECT_BUILDING_HERO;
        command->actorGuid = (uint32_t)guid;
        return true;
    }
    if (strcmp(kind, "buy_hero_upgrade") == 0) {
        uint64_t guid = 0; char step[8] = {0};
        if (!jsonU64(json, "heroGuid", &guid) || guid == 0 || guid > 0xffffffffull ||
            !jsonString(json, "optionId", command->itemKey, sizeof command->itemKey) ||
            !jsonString(json, "stepCode", step, sizeof step) || strlen(step) != 1) {
            _snprintf(reason, reasonsz, "invalid hero upgrade selector"); return false;
        }
        command->kind = AGENT_BUY_HERO_UPGRADE;
        command->actorGuid = (uint32_t)guid;
        command->sym = (uint8_t)step[0];
        return true;
    }
    if (strcmp(kind, "buy_town_item") == 0) {
        if (!jsonString(json, "itemId", command->itemKey, sizeof command->itemKey)) {
            _snprintf(reason, reasonsz, "missing town item ID"); return false;
        }
        command->kind = AGENT_BUY_TOWN_ITEM;
        return true;
    }
    if (strcmp(kind, "assign_town_activity") == 0 ||
        strcmp(kind, "cancel_town_activity") == 0) {
        uint64_t slot = 0, guid = 0;
        if (!jsonString(json, "activityId", command->itemKey, sizeof command->itemKey) ||
            !jsonU64(json, "slot", &slot) || slot < 1 || slot > 16) {
            _snprintf(reason, reasonsz, "invalid town activity selector"); return false;
        }
        if (strcmp(kind, "assign_town_activity") == 0 &&
            (!jsonU64(json, "heroGuid", &guid) || guid == 0 || guid > 0xffffffffull)) {
            _snprintf(reason, reasonsz, "invalid heroGuid"); return false;
        }
        command->kind = strcmp(kind, "assign_town_activity") == 0
            ? AGENT_ASSIGN_TOWN_ACTIVITY : AGENT_CANCEL_TOWN_ACTIVITY;
        command->heroIndex = (int32_t)slot;
        command->actorGuid = (uint32_t)guid;
        return true;
    }
    if (strcmp(kind, "prepare_town_treatment") == 0 || strcmp(kind, "choose_town_treatment") == 0 ||
        strcmp(kind, "confirm_town_treatment") == 0) {
        uint64_t slot = 0, guid = 0, mode = 0;
        if (!jsonString(json, "activityId", command->itemKey, sizeof command->itemKey) ||
            !jsonU64(json, "slot", &slot) || slot < 1 || slot > 16) {
            _snprintf(reason, reasonsz, "invalid treatment slot"); return false;
        }
        command->heroIndex = (int32_t)slot;
        if (!jsonU64(json, "heroGuid", &guid) || guid == 0 || guid > 0xffffffffull) {
            _snprintf(reason, reasonsz, "invalid treatment hero"); return false;
        }
        command->actorGuid = (uint32_t)guid;
        if (strcmp(kind, "prepare_town_treatment") == 0) {
            command->kind = AGENT_PREPARE_TREATMENT;
        } else if (strcmp(kind, "choose_town_treatment") == 0) {
            if (!jsonString(json, "quirkId", command->quirkId, sizeof command->quirkId) ||
                !jsonU64(json, "mode", &mode) || mode < 1 || mode > 2) {
                _snprintf(reason, reasonsz, "invalid treatment choice"); return false;
            }
            command->sym = (uint32_t)mode; command->kind = AGENT_CHOOSE_TREATMENT;
        } else command->kind = AGENT_CONFIRM_TREATMENT;
        return true;
    }
    if (strcmp(kind, "open_building_upgrades") == 0) {
        command->kind = AGENT_OPEN_BUILDING_UPGRADES;
        return true;
    }
    if (strcmp(kind, "buy_building_upgrade") == 0) {
        char step[8] = {0};
        if (!jsonString(json, "trackId", command->itemKey, sizeof command->itemKey) ||
            !jsonString(json, "stepCode", step, sizeof step) || strlen(step) != 1) {
            _snprintf(reason, reasonsz, "invalid building upgrade selector"); return false;
        }
        command->kind = AGENT_BUY_BUILDING_UPGRADE;
        command->sym = (uint8_t)step[0];
        return true;
    }
    if (strcmp(kind, "assign_circus_contestant") == 0) {
        char heroAddress[64] = {0}; uint64_t rank = 0;
        if (!jsonString(json, "heroAddress", heroAddress, sizeof heroAddress) ||
            !jsonU64(json, "rank", &rank) || rank < 1 || rank > 4) {
            _snprintf(reason, reasonsz, "invalid circus contestant selector"); return false;
        }
        char* end = nullptr;
        unsigned long long hero = _strtoui64(heroAddress, &end, 0);
        if (end == heroAddress || *end != 0 || hero <= 0x10000ull) {
            _snprintf(reason, reasonsz, "invalid circus hero address"); return false;
        }
        command->kind = AGENT_ASSIGN_CIRCUS_CONTESTANT;
        command->elementId = (int64_t)hero;
        command->heroIndex = (int32_t)rank;
        return true;
    }
    if (strcmp(kind, "activate_circus_hero") == 0) {
        uint64_t actor = 0;
        if (!jsonU64(json, "actorGuid", &actor) || actor == 0 || actor > 0xffffffffull) {
            _snprintf(reason, reasonsz, "invalid circus actor GUID"); return false;
        }
        command->kind = AGENT_ACTIVATE_CIRCUS_HERO;
        command->actorGuid = (uint32_t)actor;
        return true;
    }

    if (strcmp(kind, "key_press") == 0) {
        uint64_t sym = 0, mod = 0;
        if (!jsonU64(json, "sym", &sym) || sym > 0xffffffffull) {
            _snprintf(reason, reasonsz, "invalid key sym");
            return false;
        }
        if (jsonU64(json, "mod", &mod) && mod > 0xffffull) {
            _snprintf(reason, reasonsz, "invalid key mod");
            return false;
        }
        command->kind = AGENT_KEY_PRESS;
        command->sym = (uint32_t)sym;
        command->mod = (uint16_t)mod;
        command->elementId = 0;
        return true;
    }

    if (strcmp(kind, "click_element") == 0 || strcmp(kind, "activate_element") == 0) {
        char id[64];
        if (!jsonString(json, "elementId", id, sizeof id)) {
            _snprintf(reason, reasonsz, "invalid elementId");
            return false;
        }
        char* end = nullptr;
        unsigned long long parsed = _strtoui64(id, &end, 0);
        if (end == id || *end != 0) {
            _snprintf(reason, reasonsz, "invalid elementId");
            return false;
        }
        command->kind = strcmp(kind, "activate_element") == 0
            ? AGENT_ACTIVATE_ELEMENT : AGENT_CLICK_ELEMENT;
        command->sym = 0;
        command->mod = 0;
        command->elementId = (int64_t)parsed;
        return true;
    }

    if (strcmp(kind, "inspect_state") == 0) {
        command->kind = AGENT_INSPECT_STATE;
        command->sym = 0;
        command->mod = 0;
        command->elementId = 0;
        return true;
    }

    if (strcmp(kind, "inspect_map") == 0) {
        command->kind = AGENT_INSPECT_MAP;
        command->sym = 0;
        command->mod = 0;
        command->elementId = 0;
        return true;
    }

    if (strcmp(kind, "disarm_trap") == 0) {
        uint64_t propIndex = 0, heroIndex = 0;
        if (!jsonU64(json, "propIndex", &propIndex) || propIndex > 31 ||
            !jsonU64(json, "heroIndex", &heroIndex) || heroIndex > 7) {
            _snprintf(reason, reasonsz, "invalid trap or hero index");
            return false;
        }
        command->kind = AGENT_DISARM_TRAP;
        command->propIndex = (int32_t)propIndex;
        command->heroIndex = (int32_t)heroIndex;
        return true;
    }

    if (strcmp(kind, "select_raid_hero") == 0) {
        uint64_t heroGuid = 0;
        if (!jsonU64(json, "heroGuid", &heroGuid) || heroGuid == 0 || heroGuid > 0xffffffffull) {
            _snprintf(reason, reasonsz, "invalid heroGuid");
            return false;
        }
        command->kind = AGENT_SELECT_RAID_HERO;
        command->actorGuid = (uint32_t)heroGuid;
        return true;
    }

    if (strcmp(kind, "consolidate_inventory") == 0) {
        command->kind = AGENT_CONSOLIDATE_INVENTORY;
        return true;
    }

    if (strcmp(kind, "commit_item_target") == 0 ||
        strcmp(kind, "commit_combat_target") == 0 ||
        strcmp(kind, "activate_combat_skill") == 0 || strcmp(kind, "commit_camp_target") == 0) {
        uint64_t targetGuid = 0;
        if (strcmp(kind, "activate_combat_skill") != 0 &&
            (!jsonU64(json, "targetGuid", &targetGuid) || targetGuid == 0 || targetGuid > 0xffffffffull)) {
            _snprintf(reason, reasonsz, "invalid targetGuid");
            return false;
        }
        command->kind = strcmp(kind, "commit_item_target") == 0
            ? AGENT_COMMIT_ITEM_TARGET : strcmp(kind, "activate_combat_skill") == 0
            ? AGENT_ACTIVATE_COMBAT_SKILL : strcmp(kind, "commit_camp_target") == 0
            ? AGENT_COMMIT_CAMP_TARGET : AGENT_COMMIT_COMBAT_TARGET;
        command->targetGuid = (uint32_t)targetGuid;
        if (command->kind == AGENT_COMMIT_ITEM_TARGET) {
            uint64_t slot = 0, amount = 0;
            if (!jsonU64(json, "inventorySlot", &slot) || slot > 255 ||
                !jsonU64(json, "expectedAmount", &amount) || amount == 0 || amount > 0xffffffffull) {
                _snprintf(reason, reasonsz, "invalid inventory slot or expected amount"); return false;
            }
            if (!jsonString(json, "itemKey", command->itemKey, sizeof command->itemKey)) {
                _snprintf(reason, reasonsz, "missing itemKey"); return false;
            }
            command->inventorySlot = (int32_t)slot;
            command->expectedAmount = (uint32_t)amount;
        } else {
            uint64_t actor = 0; char id[64]; char* end = nullptr;
            if (!jsonU64(json, "actorGuid", &actor) || actor == 0 || actor > 0xffffffffull ||
                !jsonString(json, "skillElementId", id, sizeof id)) {
                _snprintf(reason, reasonsz, "missing actor GUID or skill element ID"); return false;
            }
            unsigned long long element = _strtoui64(id, &end, 0);
            if (end == id || *end != 0 || element == 0) {
                _snprintf(reason, reasonsz, "invalid skill element ID"); return false;
            }
            command->actorGuid = (uint32_t)actor;
            command->elementId = (int64_t)element;
        }
        return true;
    }

    _snprintf(reason, reasonsz, "unsupported command kind");
    return false;
}

static void reply(HANDLE pipe, const char* commandId, const char* status,
                  const char* reason = nullptr) {
    char response[768];
    if (reason && reason[0])
        _snprintf(response, sizeof response,
                  "{\"commandId\":\"%s\",\"status\":\"%s\",\"reason\":\"%s\"}\n",
                  commandId, status, reason);
    else
        _snprintf(response, sizeof response,
                  "{\"commandId\":\"%s\",\"status\":\"%s\"}\n",
                  commandId, status);
    response[sizeof response - 1] = 0;
    DWORD written = 0;
    WriteFile(pipe, response, (DWORD)strlen(response), &written, nullptr);
    FlushFileBuffers(pipe);
}

static DWORD WINAPI agentPipeThread(LPVOID) {
    PSECURITY_DESCRIPTOR securityDescriptor = currentUserPipeSecurity();
    if (!securityDescriptor) {
        logLine("agent-ipc: refused to start without current-user pipe ACL error=%lu",
                GetLastError());
        g_agentPipeStarted = false;
        return 0;
    }
    SECURITY_ATTRIBUTES security = {};
    security.nLength = sizeof security;
    security.lpSecurityDescriptor = securityDescriptor;
    security.bInheritHandle = FALSE;

    for (;;) {
        HANDLE pipe = CreateNamedPipeA(
            g_agentPipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            1, 4096, 4096, 0, &security);
        if (pipe == INVALID_HANDLE_VALUE) {
            logLine("agent-ipc: CreateNamedPipe failed error=%lu", GetLastError());
            Sleep(1000);
            continue;
        }

        BOOL connected = ConnectNamedPipe(pipe, nullptr) ||
                         GetLastError() == ERROR_PIPE_CONNECTED;
        if (connected) {
            char request[4096];
            DWORD read = 0;
            if (ReadFile(pipe, request, sizeof request - 1, &read, nullptr) && read > 0) {
                request[read] = 0;
                char* newline = strchr(request, '\n');
                if (newline) *newline = 0;
                char commandId[96] = { 0 };
                char reason[160] = { 0 };
                AgentCommand command = {};
                if (!jsonString(request, "commandId", commandId, sizeof commandId)) {
                    reply(pipe, "unknown", "rejected", "missing commandId");
                } else if (!parseAgentCommand(request, &command, reason, sizeof reason)) {
                    reply(pipe, commandId, "rejected", reason);
                } else if (!queueAgentCommand(command)) {
                    reply(pipe, commandId, "rejected", "game command queue full");
                } else {
                    reply(pipe, commandId, "queued");
                }
            }
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}

void agentIpcStart() {
    if (g_agentPipeStarted) return;
    char configured[256] = { 0 };
    DWORD length = GetEnvironmentVariableA("DD1_AGENT_PIPE", configured, sizeof configured);
    if (length == 0) {
        logLine("agent-ipc: disabled (DD1_AGENT_PIPE is not set)");
        return;
    }
    if (length >= sizeof configured || strncmp(configured, "\\\\.\\pipe\\", 9) != 0) {
        logLine("agent-ipc: refused invalid DD1_AGENT_PIPE");
        return;
    }
    strncpy(g_agentPipeName, configured, sizeof g_agentPipeName - 1);
    g_agentPipeStarted = true;
    HANDLE thread = CreateThread(nullptr, 0, agentPipeThread, nullptr, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
        logLine("agent-ipc: listening on %s", g_agentPipeName);
    } else {
        g_agentPipeStarted = false;
        logLine("agent-ipc: CreateThread failed error=%lu", GetLastError());
    }
}

static void agentCleanField(char* text) {
    if (!text) return;
    for (char* at = text; *at; ++at) {
        if (*at == '"') *at = '\'';
        else if (*at == '\r' || *at == '\n' || *at == '\t') *at = ' ';
    }
}

static const char* agentActionKind(int kind) {
    switch (kind) {
        case AB_SKILL:    return "skill";
        case AB_PASS:     return "pass";
        case AB_REORDER:  return "reorder";
        case AB_REST:     return "rest";
        default:          return "portrait";
    }
}

static const char* agentActionName(int kind) {
    switch (kind) {
        case AB_PASS:     return "Pass";
        case AB_REORDER:  return "Move";
        case AB_REST:     return "Rest";
        default:          return "Portrait";
    }
}

static void agentInspectState(uintptr_t base) {
    logLine("agent-state: begin");

    if (ringPanel(base)) ringAgentInspect(base);
    pitAgentInspect(base);

    const uintptr_t activeHero = abSelectedHero(base);
    RvEntry room[RV_MAX_ROWS];
    const int roomCount = rvBuildRoom(base, room, RV_MAX_ROWS);
    const int conditionMask = SP_COND_ALL & ~(SP_COND_HEALTH | SP_COND_STRESS);
    for (int i = 0; i < roomCount; ++i) {
        const RvEntry& row = room[i];
        if (row.kind != RV_ACTOR || !row.actor) continue;

        char name[256] = { 0 };
        char health[160] = { 0 };
        char stress[160] = { 0 };
        char conditions[AB_TIP_LINE_SZ] = { 0 };
        if (row.enemy)
            rvMonsterName(base, row.actor, name, sizeof name);
        else
            abHeroLabelOf(base, row.actor, name, sizeof name);
        abHeroHealth(base, row.actor, health, sizeof health);
        if (!row.enemy || pitInMatch(base)) abHeroStress(base, row.actor, stress, sizeof stress);
        spConditionsInto(base, row.actor, conditionMask, conditions, sizeof conditions);
        agentCleanField(name);
        agentCleanField(health);
        agentCleanField(stress);
        agentCleanField(conditions);
        uint32_t actorGuid = 0;
        if (!row.enemy) safeReadU32(row.actor + ACTOR_ID_OFF, &actorGuid);
        uint32_t runtimeGuid = 0;
        actorRuntimeGuid(row.actor, &runtimeGuid);
        logLine(
            "agent-state: actor side=%s idx=%d slot=%d-%d address=%p guid=%u active=%d name=\"%s\" health=\"%s\" stress=\"%s\" conditions=\"%s\" runtime_guid=%u",
            row.enemy ? "enemy" : "party", row.idx, row.slot, row.slotEnd,
            (void*)row.actor, actorGuid, row.actor == activeHero ? 1 : 0,
            name, health, stress, conditions, runtimeGuid);
        if (!row.enemy) {
            float chance = 0.0f;
            if (rvTrapDisarmChance(base, row.actor, &chance))
                logLine("agent-state: trap_chance address=%p hero_index=%d chance=%.1f",
                        (void*)row.actor, row.idx, chance);
        }

        char details[AB_TIP_MAX_LINES][AB_TIP_LINE_SZ];
        for (int k = 0; k < AB_TIP_MAX_LINES; ++k) details[k][0] = 0;
        int detailCount = spHeroTipLines(base, row.actor, row.slot, row.slotEnd,
                                         false, row.enemy, details, 0, AB_TIP_MAX_LINES);
        if (detailCount >= 2) detailCount -= 2; // omit the two UI navigation hints
        for (int k = 0; k < detailCount; ++k) {
            agentCleanField(details[k]);
            logLine("agent-state: actor_detail address=%p category=summary line=%d text=\"%s\"",
                    (void*)row.actor, k, details[k]);
        }
        for (int k = 0; k < AB_TIP_MAX_LINES; ++k) details[k][0] = 0;
        const int resistCount = spHeroResistLines(base, row.actor, row.slot, row.slotEnd,
                                                   row.enemy, details, AB_TIP_MAX_LINES);
        for (int k = 1; k < resistCount; ++k) { // row zero repeats the actor title
            agentCleanField(details[k]);
            logLine("agent-state: actor_detail address=%p category=resist line=%d text=\"%s\"",
                    (void*)row.actor, k - 1, details[k]);
        }
        if (!row.enemy) {
            for (int k = 0; k < AB_TIP_MAX_LINES; ++k) details[k][0] = 0;
            const int quirkCount = csHeroQuirkLines(base, row.actor, false,
                                                     details, AB_TIP_MAX_LINES);
            for (int k = 0; k < quirkCount; ++k) {
                agentCleanField(details[k]);
                logLine("agent-state: actor_detail address=%p category=quirk line=%d text=\"%s\"",
                        (void*)row.actor, k, details[k]);
            }
            for (int k = 0; k < AB_TIP_MAX_LINES; ++k) details[k][0] = 0;
            const int diseaseCount = csHeroQuirkLines(base, row.actor, true,
                                                       details, AB_TIP_MAX_LINES);
            for (int k = 0; k < diseaseCount; ++k) {
                agentCleanField(details[k]);
                logLine("agent-state: actor_detail address=%p category=disease line=%d text=\"%s\"",
                        (void*)row.actor, k, details[k]);
            }
        }
    }

    for (int i = 0; i < roomCount; ++i) {
        const RvEntry& row = room[i];
        if (row.kind != RV_PROP || !row.obj) continue;
        char name[256] = { 0 };
        bool reachable = false;
        int direction = 0;
        float dx = 0.0f;
        rvPropName(base, row.obj, name, sizeof name);
        rvPropReach(base, row.obj, &reachable, &direction, &dx);
        agentCleanField(name);
        logLine(
            "agent-state: prop index=%d address=%p active=%d trap=%d reachable=%d direction=%d dx=%.3f name=\"%s\"",
            row.idx, (void*)row.obj, rvPropActive(row.obj) ? 1 : 0,
            rvPropIsTrap(row.obj) ? 1 : 0, reachable ? 1 : 0, direction, dx, name);
    }

    uintptr_t inventoryBegin = 0; int inventorySlots = 0;
    if (invItemVector(base, &inventoryBegin, &inventorySlots)) {
        int occupied = 0;
        for (int i = 0; i < inventorySlots; ++i) {
            uint32_t amount = 0;
            if (safeReadU32(inventoryBegin + (uintptr_t)i * ITEM_STRIDE + ITEM_AMOUNT_OFF, &amount) &&
                (int32_t)amount > 0) occupied++;
        }
        logLine("agent-state: inventory begin slots=%d occupied=%d", inventorySlots, occupied);
        for (int i = 0; i < inventorySlots; ++i) {
            uintptr_t item = inventoryBegin + (uintptr_t)i * ITEM_STRIDE;
            uint32_t amount = 0;
            if (!safeReadU32(item + ITEM_AMOUNT_OFF, &amount) || (int32_t)amount < 1) continue;
            char type[64] = {0}, itemId[64] = {0}, key[192] = {0}, name[256] = {0};
            invItemName(base, item, type, itemId, key, name);
            agentCleanField(type);
            agentCleanField(itemId);
            agentCleanField(key);
            agentCleanField(name);
            logLine(
                "agent-state: inventory slot=%d amount=%u type=\"%s\" item_id=\"%s\" key=\"%s\" name=\"%s\"",
                i, amount, type, itemId, key, name);
        }
        logLine("agent-state: inventory end");
    }

    embarkAgentInspect(base);
    partyAgentInspect(base);
    riAgentInspect(base);
    provisionAgentInspect(base);
    buildingAgentInspect(base);
    evAgentInspect(base);
    lootAgentInspect(base);
    lightAgentInspect(base);
    campAgentInspect(base);
    qtAgentInspect(base);
    rrAgentInspect(base);

    ActionItem items[AB_MAX_ITEMS];
    uintptr_t skills[AB_MAX_SKILLS];
    const int itemCount = abBuildBar(base, items, AB_MAX_ITEMS);
    const int skillCount = abSkillList(base, skills, AB_MAX_SKILLS);
    for (int i = 0; i < itemCount; ++i) {
        const ActionItem& item = items[i];
        char name[256] = { 0 };
        int skillSlot = 0;
        if (item.kind == AB_SKILL) {
            skillSlot = item.skillIdx + 1;
            if (item.skillIdx >= 0 && item.skillIdx < skillCount)
                abSkillName(base, skills[item.skillIdx], name, sizeof name);
        } else {
            strncpy(name, agentActionName(item.kind), sizeof name - 1);
        }
        agentCleanField(name);
        if (item.kind == AB_SKILL)
            logLine(
                "agent-state: action kind=%s index=%d skill_slot=%d element=0x%llx name=\"%s\"",
                agentActionKind(item.kind), i, skillSlot,
                (unsigned long long)item.id, name);
        else
            logLine(
                "agent-state: action kind=%s index=%d element=0x%llx name=\"%s\"",
                agentActionKind(item.kind), i,
                (unsigned long long)item.id, name);

        if (item.kind == AB_SKILL && item.skillIdx >= 0) {
            char lines[AB_TIP_MAX_LINES][AB_TIP_LINE_SZ];
            int lineCount = 0;
            if (campInSkillPhase(base))
                lineCount = campBarLines(base, item.skillIdx, lines);
            else if (item.skillIdx < skillCount)
                lineCount = abBuildSkillLines(base, skills[item.skillIdx], activeHero, name, lines);
            for (int k = 0; k < lineCount; ++k) {
                agentCleanField(lines[k]);
                logLine("agent-state: skill_detail skill_slot=%d line=%d text=\"%s\"",
                        skillSlot, k, lines[k]);
            }
        }
    }

    logLine("agent-state: end");
}

// Correlate game-thread acceptance with the transport acknowledgement. Semantic
// result lines occur inside/after this scope and are still required by Copilot.
struct AgentCommandTrace {
    const char* id;
    bool accepted;
    AgentCommandTrace(const char* value) : id(value), accepted(false) {
        logLine("agent-command: begin id=%s", id);
    }
    ~AgentCommandTrace() { logLine("agent-command: end id=%s accepted=%d", id, accepted ? 1 : 0); }
};

void agentIpcService(uintptr_t base) {
    AgentCommand command = {};
    if (!popAgentCommand(&command)) return;
    AgentCommandTrace trace(command.commandId);

    if (command.kind == AGENT_ASSIGN_PARTY_HERO) {
        trace.accepted = partyAgentAssign(base, command.actorGuid, command.heroIndex);
        return;
    }
    if (command.kind == AGENT_SELECT_QUEST) {
        trace.accepted = embarkAgentSelectIndex(base, command.heroIndex);
        return;
    }
    if (command.kind == AGENT_BUY_PROVISION) {
        trace.accepted = provisionAgentBuy(base, command.itemKey);
        return;
    }
    if (command.kind == AGENT_EQUIP_TRINKET || command.kind == AGENT_UNEQUIP_TRINKET) {
        bool equip = command.kind == AGENT_EQUIP_TRINKET;
        trace.accepted = equip ? riAgentEquip(base, command.actorGuid, command.heroIndex, command.inventorySlot, command.itemKey)
            : riAgentUnequip(base, command.actorGuid, command.heroIndex, command.itemKey);
        logLine("agent-ipc: serviced %s hero_guid=%u slot=%d accepted=%d", equip ? "equip_trinket" : "unequip_trinket",
                command.actorGuid, command.heroIndex, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_SELECT_BUILDING_HERO) {
        trace.accepted = buildingAgentSelectHero(base, command.actorGuid);
        logLine("agent-ipc: serviced select_building_hero hero_guid=%u accepted=%d",
                command.actorGuid, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_BUY_HERO_UPGRADE) {
        trace.accepted = buildingAgentBuyHeroUpgrade(base, command.actorGuid, command.itemKey,
                                                     (uint8_t)command.sym);
        logLine("agent-ipc: serviced buy_hero_upgrade hero_guid=%u option=\"%s\" step=%c accepted=%d",
                command.actorGuid, command.itemKey, (char)command.sym, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_BUY_TOWN_ITEM) {
        trace.accepted = buildingAgentBuyShopItem(base, command.itemKey);
        logLine("agent-ipc: serviced buy_town_item item=\"%s\" accepted=%d",
                command.itemKey, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_ASSIGN_TOWN_ACTIVITY) {
        trace.accepted = buildingAgentAssignActivity(base, command.itemKey, command.heroIndex,
                                                     command.actorGuid);
        logLine("agent-ipc: serviced assign_town_activity activity=\"%s\" slot=%d hero_guid=%u accepted=%d",
                command.itemKey, command.heroIndex, command.actorGuid, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_CANCEL_TOWN_ACTIVITY) {
        trace.accepted = buildingAgentCancelActivity(base, command.itemKey, command.heroIndex);
        logLine("agent-ipc: serviced cancel_town_activity activity=\"%s\" slot=%d accepted=%d",
                command.itemKey, command.heroIndex, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_PREPARE_TREATMENT || command.kind == AGENT_CHOOSE_TREATMENT ||
        command.kind == AGENT_CONFIRM_TREATMENT) {
        const char* name = command.kind == AGENT_PREPARE_TREATMENT ? "prepare_town_treatment"
            : command.kind == AGENT_CHOOSE_TREATMENT ? "choose_town_treatment" : "confirm_town_treatment";
        trace.accepted = command.kind == AGENT_PREPARE_TREATMENT
            ? buildingAgentPrepareTreatment(base, command.itemKey, command.heroIndex, command.actorGuid)
            : command.kind == AGENT_CHOOSE_TREATMENT
              ? buildingAgentChooseTreatment(base, command.itemKey, command.heroIndex, command.quirkId, (int)command.sym, command.actorGuid)
              : buildingAgentConfirmTreatment(base, command.itemKey, command.heroIndex, command.actorGuid);
        logLine("agent-ipc: serviced %s activity=\"%s\" slot=%d accepted=%d", name,
                command.itemKey, command.heroIndex, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_OPEN_BUILDING_UPGRADES) {
        trace.accepted = buildingAgentOpenUpgrades(base);
        logLine("agent-ipc: serviced open_building_upgrades accepted=%d", trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_BUY_BUILDING_UPGRADE) {
        trace.accepted = buildingAgentBuyUpgrade(base, command.itemKey, (uint8_t)command.sym);
        logLine("agent-ipc: serviced buy_building_upgrade track=\"%s\" step=%c accepted=%d",
                command.itemKey, (char)command.sym, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_ASSIGN_CIRCUS_CONTESTANT) {
        trace.accepted = ringAgentAssign(base, (uintptr_t)command.elementId, command.heroIndex);
        logLine("agent-ipc: serviced assign_circus_contestant hero=%p rank=%d accepted=%d",
                (void*)(uintptr_t)command.elementId, command.heroIndex, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_ACTIVATE_CIRCUS_HERO) {
        trace.accepted = pitAgentActivateGuid(base, command.actorGuid);
        logLine("agent-ipc: serviced activate_circus_hero actor_guid=%u accepted=%d",
                command.actorGuid, trace.accepted ? 1 : 0);
        return;
    }
    if (command.kind == AGENT_ACTIVATE_EVENT_OPTION) {
        trace.accepted = evAgentActivateOption(base, command.heroIndex);
        return;
    }

    if (command.kind == AGENT_KEY_PRESS) {
        bool accepted = agentRouteKey(base, command.sym, command.mod);
        logLine("agent-ipc: serviced key sym=0x%x mod=0x%x accepted=%d",
                command.sym, command.mod, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_ACTIVATE_COMBAT_SKILL) {
        trace.accepted = abAgentActivateSkill(base, command.actorGuid, command.elementId);
        return;
    }

    if (command.kind == AGENT_ACTIVATE_ELEMENT) {
        bool accepted = frontEndActivateElementId(command.elementId);
        logLine("agent-ipc: serviced activate element=0x%llx accepted=%d",
                (unsigned long long)command.elementId, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_CLICK_ELEMENT) {
        bool accepted = false;
        bool routedCampSkill = false;
        if (campInSkillPhase(base)) {
            ActionItem items[AB_MAX_ITEMS];
            const int n = abBuildBar(base, items, AB_MAX_ITEMS);
            for (int i = 0; i < n; ++i) {
                if (items[i].kind != AB_SKILL || items[i].id != command.elementId) continue;
                // Route agent clicks through the accessibility action-bar path.
                // A raw front-end click bypasses campSkillNeedsTarget(), leaving
                // individual skills armed in the game without opening camptarget.
                routedCampSkill = true;
                accepted = campUseSkill(base, &items[i]);
                logLine("agent-ipc: routed camp skill click element=0x%llx slot=%d",
                        (unsigned long long)command.elementId, items[i].skillIdx);
                break;
            }
        }
        if (!routedCampSkill) {
            accepted = frontEndClickElementId(command.elementId);
            if (accepted) abObserveAgentElementClick(base, command.elementId);
        }
        logLine("agent-ipc: serviced click element=0x%llx accepted=%d",
                 (unsigned long long)command.elementId, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_INSPECT_STATE) {
        agentInspectState(base);
        logLine("agent-ipc: serviced inspect_state accepted=1");
        trace.accepted = true;
        return;
    }

    if (command.kind == AGENT_INSPECT_MAP) {
        agentInspectMap(base);
        logLine("agent-ipc: serviced inspect_map accepted=1");
        trace.accepted = true;
        return;
    }

    if (command.kind == AGENT_DISARM_TRAP) {
        const bool accepted = rvAgentDisarmTrap(base, command.propIndex, command.heroIndex);
        logLine("agent-ipc: serviced disarm_trap prop_index=%d hero_index=%d accepted=%d",
                command.propIndex, command.heroIndex, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_SELECT_RAID_HERO) {
        const bool accepted = rvAgentSelectHeroGuid(base, command.actorGuid);
        logLine("agent-ipc: serviced select_raid_hero hero_guid=%u accepted=%d",
                command.actorGuid, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_CONSOLIDATE_INVENTORY) {
        int merges = 0, freed = 0;
        const bool accepted = invAgentConsolidate(base, &merges, &freed);
        logLine("agent-ipc: serviced consolidate_inventory merges=%d freed=%d accepted=%d",
                merges, freed, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_COMMIT_ITEM_TARGET) {
        const bool accepted = iuAgentCommitGuid(base, command.targetGuid, command.inventorySlot, command.expectedAmount, command.itemKey);
        logLine("agent-ipc: serviced commit_item_target target_guid=%u accepted=%d",
                command.targetGuid, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }

    if (command.kind == AGENT_COMMIT_CAMP_TARGET) {
        trace.accepted = campAgentCommitGuid(base, command.actorGuid, command.elementId, command.targetGuid);
        return;
    }

    if (command.kind == AGENT_COMMIT_COMBAT_TARGET) {
        const bool accepted = tsAgentCommitGuid(base, command.targetGuid, command.actorGuid, command.elementId);
        logLine("agent-ipc: serviced commit_combat_target target_guid=%u accepted=%d",
                command.targetGuid, accepted ? 1 : 0);
        trace.accepted = accepted;
        return;
    }
}
