/*
 * Zombie Look: players toggle cosmetic zombie effects on their own character
 * with .zombie. The character keeps its model and gear. The choice is saved
 * per character and the effects come back at login and after resurrection.
 * GMs can try other effects live with .zombie auras <id> [id...]; that change
 * lasts until the next restart or config reload.
 */

#include "Chat.h"
#include "CommandScript.h"
#include "Config.h"
#include "Log.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"
#include "StringConvert.h"
#include "Tokenize.h"
#include "WorldScript.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"
#include <vector>

using namespace Acore::ChatCommands;

namespace
{
    constexpr char const* SETTING_SOURCE = "mod-zombie-look";
    constexpr uint32 SETTING_ENABLED = 0;

    bool zombieLookEnabled = true;
    std::string zombieAuraConfig;
    std::vector<uint32> zombieAuras;

    bool WantsZombieLook(Player* player)
    {
        return player->GetPlayerSetting(SETTING_SOURCE, SETTING_ENABLED).IsEnabled();
    }

    void ApplyZombieLook(Player* player)
    {
        for (uint32 spellId : zombieAuras)
            if (!player->HasAura(spellId))
                player->AddAura(spellId, player);
    }

    void RemoveZombieLook(Player* player)
    {
        for (uint32 spellId : zombieAuras)
            player->RemoveAurasDueToSpell(spellId);
    }

    // Parses space-separated spell IDs; invalid entries go to `bad`.
    std::vector<uint32> ParseAuraList(std::string_view list, std::vector<std::string>& bad)
    {
        std::vector<uint32> auras;
        for (std::string_view token : Acore::Tokenize(list, ' ', false))
        {
            Optional<uint32> spellId = Acore::StringTo<uint32>(token);
            if (spellId && sSpellMgr->GetSpellInfo(*spellId))
                auras.push_back(*spellId);
            else
                bad.emplace_back(token);
        }

        return auras;
    }

    std::string AuraListToString()
    {
        std::string out;
        for (uint32 spellId : zombieAuras)
        {
            if (!out.empty())
                out += ' ';

            out += std::to_string(spellId);
            if (SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId))
                out += Acore::StringFormat(" ({})", info->SpellName[LOCALE_enUS]);
        }

        return out.empty() ? "none" : out;
    }

    // Swap the effects on every online zombie to a new list.
    void ReplaceAuras(std::vector<uint32> const& newAuras)
    {
        std::vector<Player*> zombies;
        for (auto const& [accountId, session] : sWorldSessionMgr->GetAllSessions())
        {
            Player* player = session ? session->GetPlayer() : nullptr;
            if (player && player->IsInWorld() && WantsZombieLook(player))
                zombies.push_back(player);
        }

        for (Player* player : zombies)
            RemoveZombieLook(player);

        zombieAuras = newAuras;

        for (Player* player : zombies)
            if (player->IsAlive())
                ApplyZombieLook(player);
    }
}

class ZombieLookWorldScript : public WorldScript
{
public:
    ZombieLookWorldScript() : WorldScript("ZombieLookWorldScript",
        { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP }) { }

    void OnAfterConfigLoad(bool reload) override
    {
        zombieLookEnabled = sConfigMgr->GetOption<bool>("ZombieLook.Enable", true);
        zombieAuraConfig = sConfigMgr->GetOption<std::string>("ZombieLook.Auras", "41290 51201");

        // At first load the spell data isn't loaded yet; OnStartup parses it then.
        if (reload)
            LoadAuras();
    }

    void OnStartup() override
    {
        LoadAuras();
    }

    static void LoadAuras()
    {
        std::vector<std::string> bad;
        zombieAuras = ParseAuraList(zombieAuraConfig, bad);
        for (std::string const& token : bad)
            LOG_ERROR("module", "ZombieLook: '{}' in ZombieLook.Auras is not a valid spell, skipped.", token);
    }
};

class ZombieLookPlayerScript : public PlayerScript
{
public:
    ZombieLookPlayerScript() : PlayerScript("ZombieLookPlayerScript",
        { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_PLAYER_RESURRECT }) { }

    void OnPlayerLogin(Player* player) override
    {
        if (zombieLookEnabled && WantsZombieLook(player))
            ApplyZombieLook(player);
        else
            RemoveZombieLook(player); // saved auras from before the module was disabled
    }

    // Dying strips the auras, so put them back once the player is alive again.
    void OnPlayerResurrect(Player* player, float /*restorePercent*/, bool& /*applySickness*/) override
    {
        if (zombieLookEnabled && WantsZombieLook(player))
            ApplyZombieLook(player);
    }
};

class ZombieLookCommandScript : public CommandScript
{
public:
    ZombieLookCommandScript() : CommandScript("ZombieLookCommandScript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable commandTable =
        {
            { "zombie", HandleZombieCommand, SEC_PLAYER, Console::No }
        };

        return commandTable;
    }

    // .zombie toggles; .zombie on / .zombie off set it explicitly.
    // GM only: .zombie auras [id id ...] shows or replaces the effect list live.
    static bool HandleZombieCommand(ChatHandler* handler, Tail args)
    {
        Player* player = handler->GetPlayer();
        if (!player)
            return false;

        if (!zombieLookEnabled)
        {
            handler->SendSysMessage("The zombie look is disabled on this server.");
            return true;
        }

        std::vector<std::string_view> words = Acore::Tokenize(args, ' ', false);
        bool const isGm = handler->GetSession()->GetSecurity() >= SEC_GAMEMASTER;

        if (!words.empty() && words[0] == "auras" && isGm)
            return HandleAurasSubcommand(handler, args.substr(args.find("auras") + 5));

        bool turnOn = !WantsZombieLook(player);
        if (!words.empty())
        {
            if (words[0] == "on")
                turnOn = true;
            else if (words[0] == "off")
                turnOn = false;
            else
            {
                handler->SendSysMessage(isGm ? "Usage: .zombie [on|off] or .zombie auras [spellId ...]"
                                             : "Usage: .zombie [on|off]");
                return true;
            }
        }

        player->UpdatePlayerSetting(SETTING_SOURCE, SETTING_ENABLED, turnOn ? 1 : 0);

        if (turnOn)
        {
            if (player->IsAlive())
                ApplyZombieLook(player);

            handler->SendSysMessage("Braaaains... You are now a zombie. Type .zombie again to turn it off.");
        }
        else
        {
            RemoveZombieLook(player);
            handler->SendSysMessage("You feel much less dead. Zombie look turned off.");
        }

        return true;
    }

    static bool HandleAurasSubcommand(ChatHandler* handler, std::string_view list)
    {
        std::vector<std::string> bad;
        std::vector<uint32> newAuras = ParseAuraList(list, bad);

        if (newAuras.empty() && bad.empty())
        {
            handler->PSendSysMessage("Zombie effects: {}", AuraListToString());
            handler->SendSysMessage("Change them with .zombie auras <spellId> [spellId ...] (until restart).");
            return true;
        }

        for (std::string const& token : bad)
            handler->PSendSysMessage("'{}' is not a valid spell ID, skipped.", token);

        if (newAuras.empty())
            return true;

        ReplaceAuras(newAuras);
        handler->PSendSysMessage("Zombie effects now: {}", AuraListToString());
        std::string ids;
        for (uint32 spellId : newAuras)
            ids += (ids.empty() ? "" : " ") + std::to_string(spellId);

        handler->PSendSysMessage("Online zombies updated. This lasts until restart; to keep it, set ZombieLook.Auras = \"{}\".", ids);
        if (Player* gm = handler->GetPlayer(); gm && !WantsZombieLook(gm))
            handler->SendSysMessage("You are not a zombie right now; type .zombie on to see the effects on yourself.");
        return true;
    }
};

void AddZombieLookScripts()
{
    new ZombieLookWorldScript();
    new ZombieLookPlayerScript();
    new ZombieLookCommandScript();
}
