#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <climits>
#include <limits>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "Common.h"
#include "TechData.h"
#include "BuildingData.h"
#include "GlobalState.h"
#include "DataRegistry.h"

void Kingdom::update_cached_effects(GameContext& ctx) {
    // ---------- 1. ÖØÖÃËùÓĞ»º´æÎª»ù×¼Öµ ----------
    mods.food_mod = 1.0;
    mods.gold_mod = 1.0;
    mods.military_mod = 1.0;
    mods.research_mod = 1.0;
    mods.growth_mod = 1.0;
    mods.defense_bonus = 0.0;
    mods.attack_bonus = 0.0;
    mods.tax_mod = 1.0;
    mods.building_cost_mod = 1.0;
    mods.road_speed_mod = 1.0;
    mods.rebellion_risk_mod = 1.0;
    mods.maintenance_mod = 1.0;
    mods.stability_regen_mod = 1.0;
    mods.expansion_cost_mod = 1.0;
    mods.settlement_cost_mod = 1.0;
    mods.population_cap_mod = 1.0;
    mods.war_exhaustion_mod = 1.0;
    mods.mortality_mod = 1.0;
    mods.diplomacy_mod = 0.0;
    mods.soil_degrade_mod = 0.0;
    mods.research_points_flat = 0.0;
    mods.culture_change_mod = 0.0;

    // ½¨Öş/¿Æ¼¼ÖĞµÄ³ÖĞøĞÍĞ§¹ûÍ³Ò»ÔÚ´ËÀÛ¼Ó£º
    // - apply_one_effect ÄÜ´¦ÀíµÄ£¨»º´æĞŞÕıÀà£©ÓÉÆäÖ±½ÓĞ´Èë mods ²¢·µ»Ø true£»
    // - ·µ»Ø false µÄĞ§¹ûÈôÊÇ³ÖĞøĞÍµÄ£¨ÑĞ¾¿µã¡¢ÎÄ»¯±äÇ¨£©£¬¼ÆÈë¶ÔÓ¦µÄ»º´æ×Ö¶Î£¬
    //   ÓÉ¿Æ¼¼/ÎÄ»¯ÏµÍ³°´»ØºÏÏû·Ñ£¬±ÜÃâ½¨ÖşĞ§¹û"¶¨ÒåÁËÈ´²»ÉúĞ§"¡£
    auto accumulate_effect = [this](const Effect& eff) {
        if (apply_one_effect(*this, eff)) return;
        switch (eff.stat) {
        case EffectStat::RESEARCH_POINTS:
            mods.research_points_flat += eff.value;
            break;
        case EffectStat::CULTURE_CHANGE_MOD:
            mods.culture_change_mod += eff.value;
            break;
        default:
            // ÆäÓàÎªÒ»´ÎĞÔĞ§¹û£¨STABILITY/FOOD/GOLD/POPULATION/ARMY µÈ£©£¬
            // ÓÉ¶ÔÓ¦ÏµÍ³°´ĞèÉ¨Ãè´¦Àí£¬ÕâÀï²»ÖØ¸´ÀÛ¼Ó¡£
            break;
        }
    };

    // ---------- 2. ÀÛ¼Ó½¨ÖşĞ§¹û ----------
    for (const auto& s : territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        accumulate_effect(eff);
                    }
                    break;
                }
            }
        }
    }

    // ---------- 3. ÀÛ¼Ó¿Æ¼¼Ğ§¹û ----------
    for (TechID tech_id : tech.owned) {
        for (const TechNode& tech : globalTechPool) {
            if (tech.id == tech_id) {
                for (const Effect& eff : tech.effects) {
                    accumulate_effect(eff);
                }
                break;
            }
        }
    }

    // ---------- 3.5 ¹Ø¼ü±êÇ©Çı¶¯µÄ¹æÔòĞŞÕı£¨Ã¿´ÎÖØËã£¬±ÜÃâÖØ¸´ÀÛ¼Ó£© ----------
    if (has_flag("banking")) mods.gold_mod += 0.05;
    if (has_flag("coinage")) mods.tax_mod += 0.03;
    if (has_flag("bureaucracy")) mods.tax_mod += 0.04;
    if (has_flag("harbor_tech")) mods.gold_mod += 0.03;
    if (has_flag("caravel")) mods.gold_mod += 0.05;
    if (has_flag("crop_rotation")) mods.soil_degrade_mod -= 0.30;
    if (has_flag("terrace_farming")) mods.soil_degrade_mod -= 0.10;
    if (has_flag("heavy_plow")) mods.food_mod += 0.05;
    if (has_flag("agrarian")) mods.population_cap_mod += 0.05;
    if (has_flag("sanitation")) mods.mortality_mod -= 0.15;
    if (has_flag("anatomy")) mods.mortality_mod -= 0.10;
    if (has_flag("surgery")) mods.mortality_mod -= 0.10;
    if (has_flag("epidemiology")) mods.mortality_mod -= 0.15;
    if (has_flag("alchemy")) mods.research_mod += 0.03;
    if (has_flag("printing")) mods.research_mod += 0.10;
    if (has_flag("humanism")) mods.research_mod += 0.05;
    if (has_flag("drilled")) mods.military_mod += 0.05;
    if (has_flag("siege_engineering")) mods.attack_bonus += 0.05;
    if (has_flag("fortified")) mods.defense_bonus += 0.05;
    if (has_flag("naval_warfare")) mods.attack_bonus += 0.03;
    if (has_flag("gunpowder")) mods.attack_bonus += 0.10;
    if (has_flag("professional_army")) mods.maintenance_mod -= 0.10;
    if (has_flag("feudal")) mods.maintenance_mod -= 0.05;
    if (has_flag("centralized")) mods.rebellion_risk_mod -= 0.05;
    if (has_flag("constitutional")) mods.rebellion_risk_mod -= 0.05;
    if (has_flag("democracy")) mods.stability_regen_mod += 0.10;
    if (has_flag("organized_religion")) mods.stability_regen_mod += 0.05;
    if (has_flag("compass")) mods.road_speed_mod += 0.03;

    switch (politics.gov_type) {
    case GovernmentType::FEUDAL:
        mods.maintenance_mod -= 0.15;
        mods.tax_mod -= 0.1;
        break;
    case GovernmentType::ABSOLUTISM:
        mods.rebellion_risk_mod -= 0.2;
        mods.research_mod -= 0.1;
        break;
    case GovernmentType::REPUBLICAN:
        mods.gold_mod += 0.15;
        mods.military_mod -= 0.1;
        break;
    case GovernmentType::DEMOCRACY:
        mods.growth_mod += 0.1;
        mods.research_mod += 0.15;
        break;
    default:
        break;
    }

    switch (politics.religion_type) {
    case ReligionType::POLYTHEIST:
        mods.stability_regen_mod += 0.05;
        mods.culture_change_mod += 0.1;
        break;
    case ReligionType::MONOTHEIST:
        mods.military_mod += 0.1;
        mods.research_mod -= 0.05;
        break;
    case ReligionType::HUMANIST:
        mods.research_mod += 0.1;
        mods.rebellion_risk_mod -= 0.05;
        break;
    default:
        break;
    }

    if (politics.noble_power > 60.0) {
        mods.military_mod += 0.1;
        mods.tax_mod -= 0.1;
    }
    if (politics.merchant_power > 60.0) {
        mods.gold_mod += 0.15;
        mods.mortality_mod += 0.1;
    }
    if (politics.clergy_power > 60.0) {
        mods.stability_regen_mod += 0.1;
        mods.research_mod -= 0.15;
    }
    if (mods.mortality_mod < 0.2) mods.mortality_mod = 0.2;
    if (mods.mortality_mod > 2.0) mods.mortality_mod = 2.0;

    // ---------- 4. Ó¦ÓÃÎÄÃ÷µÈ¼¶³Ö¾ÃĞŞÕıÏµÊı ----------
    // civilization.effect_mod ÓÉ update_civilization_level(ctx) Î¬»¤£¬·¶Î§ 0.3 ~ 2.0
    // µÍÎÄÃ÷³Í·££¨ÏµÊıĞ¡ÓÚ1£©£¬¸ßÎÄÃ÷¼Ó³É£¨ÏµÊı´óÓÚ1£©
    mods.growth_mod = std::max(0.6, mods.growth_mod);
    
    mods.food_mod *= civilization.effect_mod;
    mods.gold_mod *= civilization.effect_mod;
    mods.military_mod *= civilization.effect_mod;
    mods.research_mod *= civilization.effect_mod;
    mods.research_points_flat *= civilization.effect_mod;
    mods.growth_mod *= civilization.effect_mod;
    mods.defense_bonus *= civilization.effect_mod;      // ·ÀÓù¼Ó³ÉÒ²ÊÜÎÄÃ÷Ó°Ïì
    mods.attack_bonus *= civilization.effect_mod;
    mods.tax_mod *= civilization.effect_mod;
    mods.building_cost_mod /= civilization.effect_mod;   // ×¢Òâ£º³É±¾ÏµÊı£¬ÎÄÃ÷Ô½¸ß³É±¾Ô½µÍ£¨µ«¸ÃÖµÔ½´ó±íÊ¾³É±¾Ôö¼Ó£¬ËùÒÔ³ËÒÔÏµÊı¿ÉÄÜ²»ºÏÀí£¬ÎÒÃÇ¸ÄÎª³É±¾ = »ù´¡ / civilization.effect_mod£¿ÕâÀï±£³Ö¼òµ¥£¬Ö±½ÓÏà³Ë£¬ºóĞø¿Éµ÷Õû£©
    if (mods.building_cost_mod < 0.3) mods.building_cost_mod = 0.3;
    if (mods.building_cost_mod > 3.0) mods.building_cost_mod = 3.0;
    mods.road_speed_mod *= civilization.effect_mod;
    // ÅÑÂÒ·çÏÕ£ºÎÄÃ÷Ô½µÍ£¬·çÏÕÔ½¸ß£¨ÏµÊı´óÓÚ1£©
    mods.rebellion_risk_mod *= 1.0 + (1.0 - civilization.effect_mod) * 0.5;  // µ±civ_effect_mod=0.5Ê±£¬·çÏÕ=1.25£»=1.0Ê±£¬·çÏÕ=1.0£»=1.5Ê±£¬·çÏÕ=0.75
    mods.maintenance_mod *= civilization.effect_mod;    // Î¬»¤·ÑÊÜÎÄÃ÷Ó°Ïì
    // æ”¿ç­–ï¼šé‡å•†ä¸»ä¹‰ã€æˆ˜äº‰é¢†ä¸»ã€å¯è’™
    auto it = ctx.kingdom_policies.find(id);
    if (it != ctx.kingdom_policies.end()) {
        switch (it->second) {
            case Policy::MERCHANT:
                mods.food_mod *= 0.9;  // -10% ç²®é£Ÿäº§å‡º
                mods.gold_mod *= 1.3;  // +30% è´¸æ˜“ç¨æ”¶
                break;
            case Policy::WAR_LORD:
                mods.maintenance_mod *= 0.8; // -20% å†›é˜Ÿç»´æŠ¤è´¹
                mods.population_cap_mod *= 1.2; // +20% äººå£ä¸Šé™
                break;
            case Policy::ENLIGHTENED:
                mods.research_mod *= 1.3; // +30% ç§‘ç ”ç‚¹
                break;
        }
    }
    // Í¬²½±êÇ©£º±éÀúËùÓĞÒÑÓµÓĞ¿Æ¼¼£¬½« UNLOCK_FLAG Ğ§¹ûÖĞµÄ tag ¼ÓÈë¼¯ºÏ£¨¼¯ºÏ×Ô¶¯È¥ÖØ£©
    for (TechID tid : tech.owned) {
        for (const TechNode& tech : globalTechPool) {
            if (tech.id == tid) {
                for (const Effect& eff : tech.effects) {
                    if (eff.stat == EffectStat::UNLOCK_FLAG && !eff.tag.empty()) {
                        unlocked_flags.insert(eff.tag);
                    }
                }
                break;
            }
        }
    }
}

bool Kingdom::has_coastal_settlement() const {
    // ¼ò»¯£º´æÔÚ¶¨¾Óµã¼´ÊÓÎª¾ß±¸ÑØº£Ìõ¼ş£¬¾«È·µØĞÎÅĞ¶ÏÓÉÊÀ½çÊı¾İ²¹³ä
    return !territory.settlements.empty();
}

double Kingdom::get_mortality_rate() const {
    // »ù×¼ËÀÍöÂÊ¾­Ò½ÁÆ¿Æ¼¼/ÎÀÉúÌõ¼şĞŞÕı£¬·¶Î§ 0.2~2.0 ±¶
    double rate = 0.010 * mods.mortality_mod;
    return std::max(0.0, std::min(0.5, rate));
}

bool Kingdom::has_flag(const std::string& flag) const {
    return unlocked_flags.find(flag) != unlocked_flags.end();
}
