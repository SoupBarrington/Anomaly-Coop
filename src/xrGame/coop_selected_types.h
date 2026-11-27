#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>

namespace coop_world {
// Indices are persisted in pickup receipts. Append new variants at the end.
inline const char* consumable_section(unsigned variant)
{
    static const char* const names[]={
        "medkit", "medkit_army", "medkit_scientic", "adrenalin", "akvatab",
        "analgetic", "antibio_chlor", "antibio_sulfad", "antiemetic", "antirad",
        "antirad_cystamine", "antirad_kalium", "bandage", "beans", "beer",
        "bottle_metal", "bread", "breadold", "caffeine", "chili",
        "chocolate", "chocolate_p", "cigar", "cigar1", "cigar2",
        "cigar3", "cigarettes", "cigarettes_lucky", "cigarettes_russian", "cocaine",
        "conserva", "corn", "drink_crow", "drug_anabiotic", "drug_antidot",
        "drug_booster", "drug_coagulant", "drug_psy_blockade", "drug_radioprotector", "drug_sleepingpills",
        "energy_drink", "flask", "glucose", "glucose_s", "hand_rolling_tobacco",
        "jgut", "joint", "kolbasa", "marijuana", "mineral_water",
        "mint", "morphine", "mre", "nuts", "protein",
        "raisins", "ration_ru", "ration_ukr", "rebirth", "salicidic_acid",
        "salmon", "sausage", "stimpack", "stimpack_army", "stimpack_scientic",
        "survival_kit", "tea", "tetanus", "tobacco", "tomato",
        "tushonka", "vodka", "vodka2", "vodka_quality", "water_drink",
        "yadylin",
    };
    static_assert(sizeof(names)/sizeof(names[0])<=255,"one byte with 255 reserved");
    return variant<sizeof(names)/sizeof(names[0]) ? names[variant] : nullptr;
}
inline uint8_t consumable_variant(const char* name)
{
    struct Less {bool operator()(const char* a,const char* b)const{return std::strcmp(a,b)<0;}};
    static const auto variants=[] {
        std::map<const char*,uint8_t,Less> result;
        for(unsigned i=0;const char* section=consumable_section(i);++i)result.emplace(section,uint8_t(i));
        return result;
    }();
    if(!name || !*name)return 255;
    const auto it=variants.find(name);
    return it==variants.end()?255:it->second;
}
inline bool shared_consumable(const char* name){return consumable_variant(name)!=255;}
// Engine-backed mutant families with the validated CBaseMonster state layout.
inline uint8_t selected_kind(const char* name)
{
    if (!name || !*name) return 0;
    if (shared_consumable(name)) return 2;
    static const char* const monsters[] = {
        "bibliotekar_normal", "bibliotekar_strong", "bibliotekar_weak", "bloodsucker_arena",
        "bloodsucker_black_normal", "bloodsucker_black_strong", "bloodsucker_black_weak", "bloodsucker_green_normal",
        "bloodsucker_green_strong", "bloodsucker_green_weak", "bloodsucker_normal", "bloodsucker_red_normal",
        "bloodsucker_red_strong", "bloodsucker_red_weak", "bloodsucker_strong", "bloodsucker_strong_big",
        "bloodsucker_weak", "boar_01a_hard", "boar_01a_weak", "boar_02a_hard",
        "boar_02a_strong", "boar_02a_weak", "boar_normal", "boar_strong",
        "borya_normal", "burer_arena", "burer_blue_blue", "burer_electra",
        "burer_fire", "burer_normal", "burer_normal2", "burer_weak",
        "burer_weak2", "cat_normal_a", "cat_normal_b", "cat_normal_c",
        "cat_normal_d", "cat_normal_e", "cat_strong_a", "cat_strong_afro",
        "cat_strong_b", "cat_strong_c", "cat_strong_d", "cat_strong_e",
        "cat_weak_a", "cat_weak_b", "cat_weak_c", "cat_weak_d",
        "cat_weak_e", "chimera_normal", "chimera_normal2", "chimera_normal3",
        "chimera_strong", "chimera_strong2", "chimera_strong3", "chimera_strong4",
        "chimera_weak", "controller_tubeman", "dog_build", "dog_cute",
        "dog_header", "dog_normal", "dog_normal_brown", "dog_normal_bulterier",
        "dog_normal_red", "dog_normal_white", "dog_strong", "dog_strong_black",
        "dog_strong_brown", "dog_strong_bulterier", "dog_strong_red", "dog_strong_white",
        "dog_weak", "dog_weak_brown", "dog_weak_bulterier", "dog_weak_red",
        "dog_weak_white", "flesh_01a_normal", "flesh_01a_strong", "flesh_01a_weak",
        "flesh_02a_normal", "flesh_02a_strong", "flesh_02a_weak", "flesh_03a_normal",
        "flesh_03a_strong", "flesh_bolot", "flesh_bolot1", "flesh_normal",
        "flesh_strong", "flesh_weak", "fracture_2", "fracture_3",
        "fracture_normal", "fracture_strong", "fracture_weak", "gigant_jumper",
        "gigant_normal", "gigant_strong", "gigant_weak", "labx8_poltergeist",
        "lurker_1_normal", "lurker_1_strong", "lurker_1_weak", "lurker_2_normal",
        "lurker_2_strong", "lurker_2_weak", "lurker_3_normal", "lurker_3_strong",
        "lurker_3_weak", "m_controller_normal", "m_controller_normal1111", "m_controller_normal2",
        "m_controller_normal666", "m_controller_normal777", "m_controller_normal888", "m_controller_psy",
        "m_karlik_e", "m_poltergeist_normal_black", "m_poltergeist_normal_flame", "m_poltergeist_normal_tele",
        "poltergeist_fake", "pri_a25_poltergeist", "pseudodog_arena", "pseudodog_grey_strong",
        "pseudodog_grey_weak", "pseudodog_normal", "pseudodog_strong", "pseudodog_weak",
        "psy_dog", "psy_dog_normal", "psysucker_1_normal", "psysucker_1_strong",
        "psysucker_1_weak", "psysucker_2_normal", "psysucker_2_strong", "psysucker_2_weak",
        "psysucker_3_normal", "psysucker_3_strong", "psysucker_3_weak", "psysucker_black",
        "psysucker_brown", "psysucker_normal", "psysucker_strong", "psysucker_weak",
        "psysucker_white", "rat_normal", "rat_strong", "rat_weak",
        "rat_wolf", "snork_arena",
        "snork_indoor", "snork_indoor_normal", "snork_indoor_strong", "snork_indoor_weak",
        "snork_jumper", "snork_normal", "snork_normal2", "snork_normal3",
        "snork_normal4", "snork_normal_no_mask", "snork_outdoor", "snork_strong",
        "snork_strong2", "snork_strong3", "snork_strong4", "snork_strong_no_mask",
        "snork_weak", "snork_weak2", "snork_weak3", "snork_weak4",
        "snork_weak_no_mask", "tushkano_normal", "tushkano_normal_a", "tushkano_normal_b",
        "tushkano_normal_c", "tushkano_strong", "tushkano_strong_a", "tushkano_strong_b",
        "tushkano_strong_c", "tushkano_weak", "tushkano_weak_a", "tushkano_weak_b",
        "tushkano_weak_c", "zat_b18_dog", "zat_b18_dog_little_m", "zat_b18_dog_little_two_m",
        "zombi_9", "zombi_babka_1", "zombi_babka_2", "zombi_babka_3",
        "zombi_x3", "zombi_x4", "zombie_blind", "zombie_fake",
        "zombie_ghol", "zombie_ghost", "zombie_normal", "zombie_strong",
        "zombie_teta", "zombie_weak", "zombie_wich",
    };
    const auto end=monsters+sizeof(monsters)/sizeof(monsters[0]);
    const auto found=std::lower_bound(monsters,end,name,[](const char* a,const char* b){return std::strcmp(a,b)<0;});
    return found!=end && !std::strcmp(*found,name) ? 1 : 0;
}
}
