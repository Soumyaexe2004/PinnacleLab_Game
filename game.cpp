#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace erebus {

// ============================================================================
// CORE GAME DATA & STATE MACHINE
// ============================================================================

enum class Archetype {
    Engineer,
    Security,
    Xenobiologist
};

enum class SceneId {
    Title_Select,
    Act1_Airlock,
    Act1_Bulkhead,
    Act2_MedBay,
    Act2_ServerVault,
    Act3_Approach,
    Act3_NeuralCore,
    Act4_Evacuation,
    Ending_Heroic,
    Ending_Compromise,
    Ending_Doom,
    Ending_SecretTrue
};

struct Player {
    std::string name = "Vance";
    Archetype archetype = Archetype::Engineer;
    int hp = 100;
    int maxHp = 100;
    int energy = 100;
    int maxEnergy = 100;
    int techIntellect = 9;
    std::vector<std::string> inventory;
    std::map<std::string, bool> flags;

    void initArchetype(Archetype chosen) {
        archetype = chosen;
        inventory.clear();
        flags.clear();

        switch (chosen) {
            case Archetype::Engineer:
                maxHp = 100;
                hp = 100;
                maxEnergy = 100;
                energy = 100;
                techIntellect = 9;
                inventory.push_back("Diagnostic Multi-Tool");
                break;
            case Archetype::Security:
                maxHp = 135;
                hp = 135;
                maxEnergy = 90;
                energy = 90;
                techIntellect = 5;
                inventory.push_back("Pulse Baton");
                break;
            case Archetype::Xenobiologist:
                maxHp = 80;
                hp = 80;
                maxEnergy = 110;
                energy = 110;
                techIntellect = 10;
                inventory.push_back("Bio-Scanner");
                break;
        }
    }

    std::string archetypeName() const {
        switch (archetype) {
            case Archetype::Engineer:
                return "Systems Engineer";
            case Archetype::Security:
                return "Security Officer";
            case Archetype::Xenobiologist:
                return "Xenobiologist";
        }
        return "Unknown";
    }

    bool hasItem(const std::string& item) const {
        return std::find(inventory.begin(), inventory.end(), item) != inventory.end();
    }

    void addItem(const std::string& item) {
        if (!hasItem(item)) {
            inventory.push_back(item);
        }
    }

    void removeItem(const std::string& item) {
        auto it = std::find(inventory.begin(), inventory.end(), item);
        if (it != inventory.end()) {
            inventory.erase(it);
        }
    }

    void setFlag(const std::string& key, bool value = true) {
        flags[key] = value;
    }

    bool hasFlag(const std::string& key) const {
        auto it = flags.find(key);
        return it != flags.end() && it->second;
    }

    void modifyHp(int delta) {
        hp = std::max(0, std::min(hp + delta, maxHp));
    }

    void modifyEnergy(int delta) {
        energy = std::max(0, std::min(energy + delta, maxEnergy));
    }

    bool isAlive() const {
        return hp > 0 && energy > 0;
    }
};

struct Choice {
    std::string tag;
    std::string label;
    COLORREF accentColor = RGB(56, 189, 248);
    std::function<bool(const Player&)> isAvailable;
    std::function<SceneId(Player&, std::vector<std::string>&)> execute;
};

class Scene {
public:
    Scene() = default;
    Scene(SceneId id,
          std::string actHeader,
          std::string locationTitle,
          std::function<void(Player&, std::vector<std::string>&)> onEnter,
          std::function<std::string(const Player&)> buildDescription,
          std::function<std::vector<Choice>(const Player&)> buildChoices,
          bool isEnding = false)
        : id_(id),
          actHeader_(std::move(actHeader)),
          locationTitle_(std::move(locationTitle)),
          onEnter_(std::move(onEnter)),
          buildDescription_(std::move(buildDescription)),
          buildChoices_(std::move(buildChoices)),
          isEnding_(isEnding) {}

    SceneId id() const { return id_; }
    const std::string& actHeader() const { return actHeader_; }
    const std::string& locationTitle() const { return locationTitle_; }
    bool isEnding() const { return isEnding_; }

    void triggerOnEnter(Player& player, std::vector<std::string>& logMessages) const {
        if (onEnter_) {
            onEnter_(player, logMessages);
        }
    }

    std::string description(const Player& player) const {
        return buildDescription_ ? buildDescription_(player) : "";
    }

    std::vector<Choice> availableChoices(const Player& player) const {
        std::vector<Choice> visible;
        if (!buildChoices_) {
            return visible;
        }
        for (const auto& c : buildChoices_(player)) {
            if (!c.isAvailable || c.isAvailable(player)) {
                visible.push_back(c);
            }
        }
        return visible;
    }

private:
    SceneId id_ = SceneId::Title_Select;
    std::string actHeader_;
    std::string locationTitle_;
    std::function<void(Player&, std::vector<std::string>&)> onEnter_;
    std::function<std::string(const Player&)> buildDescription_;
    std::function<std::vector<Choice>(const Player&)> buildChoices_;
    bool isEnding_ = false;
};

class GameWorld {
public:
    GameWorld() {
        registerScenes();
    }

    void startNewRun(const std::string& callsign, Archetype arch) {
        std::string trimmed = callsign;
        while (!trimmed.empty() && trimmed.front() == ' ') trimmed.erase(trimmed.begin());
        while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
        if (trimmed.empty()) trimmed = "Vance";

        player_.name = trimmed;
        player_.initArchetype(arch);
        pendingEvents_.clear();
        pendingEvents_.push_back("Docked at Erebus-9 as " + player_.name + " (" +
                                 player_.archetypeName() + ").");
        transitionTo(SceneId::Act1_Airlock);
    }

    void resetToTitle() {
        pendingEvents_.clear();
        currentScene_ = SceneId::Title_Select;
        refreshChoices();
    }

    void selectChoice(std::size_t index) {
        if (index >= activeChoices_.size()) {
            return;
        }
        pendingEvents_.clear();
        SceneId next = activeChoices_[index].execute(player_, pendingEvents_);
        if (!player_.isAlive() &&
            next != SceneId::Ending_Doom &&
            next != SceneId::Ending_Heroic &&
            next != SceneId::Ending_Compromise &&
            next != SceneId::Ending_SecretTrue &&
            next != SceneId::Title_Select) {
            player_.setFlag("doom_by_collapse", true);
            transitionTo(SceneId::Ending_Doom);
        } else {
            transitionTo(next);
        }
    }

    const Player& player() const { return player_; }
    SceneId currentSceneId() const { return currentScene_; }
    const Scene& currentScene() const { return scenes_.at(currentScene_); }
    const std::vector<std::string>& pendingEvents() const { return pendingEvents_; }
    const std::vector<Choice>& activeChoices() const { return activeChoices_; }

private:
    Player player_;
    SceneId currentScene_ = SceneId::Title_Select;
    std::map<SceneId, Scene> scenes_;
    std::vector<std::string> pendingEvents_;
    std::vector<Choice> activeChoices_;

    void transitionTo(SceneId next) {
        currentScene_ = next;
        const Scene& s = scenes_.at(currentScene_);
        if (!s.isEnding() && currentScene_ != SceneId::Title_Select) {
            s.triggerOnEnter(player_, pendingEvents_);
            if (!player_.isAlive()) {
                player_.setFlag("doom_by_collapse", true);
                currentScene_ = SceneId::Ending_Doom;
            }
        }
        refreshChoices();
    }

    void refreshChoices() {
        if (currentScene_ == SceneId::Title_Select) {
            activeChoices_.clear();
            return;
        }
        const Scene& s = scenes_.at(currentScene_);
        if (s.isEnding()) {
            activeChoices_.clear();
            activeChoices_.push_back({
                "NEW RUN",
                "Embark on another expedition (Choose New Specialist)",
                RGB(56, 189, 248),
                nullptr,
                [](Player&, std::vector<std::string>&) { return SceneId::Title_Select; }
            });
        } else {
            activeChoices_ = s.availableChoices(player_);
        }
    }

    static bool isSecretUnlocked(const Player& p) {
        if (p.hasFlag("zero_point_key")) {
            return true;
        }
        if (p.hasFlag("decoded_harmonic") &&
            (p.hasFlag("has_blackbox") || p.hasFlag("knows_lazarus_truth"))) {
            return true;
        }
        if (p.hasFlag("has_blackbox") && p.hasFlag("knows_lazarus_truth") &&
            p.hasFlag("ark_buffered")) {
            return true;
        }
        return false;
    }

    void registerScenes() {
        const COLORREF colEng = RGB(56, 189, 248);
        const COLORREF colSec = RGB(245, 158, 11);
        const COLORREF colXen = RGB(192, 132, 252);
        const COLORREF colNeu = RGB(148, 163, 184);
        const COLORREF colItem = RGB(52, 211, 153);
        const COLORREF colHero = RGB(34, 197, 94);
        const COLORREF colComp = RGB(251, 191, 36);
        const COLORREF colDoom = RGB(239, 68, 68);
        const COLORREF colTrue = RGB(56, 232, 200);

        scenes_[SceneId::Title_Select] = Scene(
            SceneId::Title_Select,
            "BRIEFING",
            "Station Erebus-9",
            nullptr,
            [](const Player&) {
                return "Your salvage cutter Kestrel locked onto a broken distress ping from "
                       "Research Station Erebus-9, drifting inside the magnetar shadow of "
                       "Theta-4. Moments after docking, magnetic clamps slammed shut and the "
                       "lights bled to emergency crimson. Something awake in Research Wing Zero "
                       "is still breathing through the vents.";
            },
            nullptr,
            false);

        // ---------------------------------------------------------------------
        // ACT I: THE BREACH
        // ---------------------------------------------------------------------
        scenes_[SceneId::Act1_Airlock] = Scene(
            SceneId::Act1_Airlock,
            "ACT I: THE BREACH",
            "Docking Ring 4 - Shattered Airlock",
            nullptr,
            [](const Player& p) {
                return "Frost creeps across the cracked viewport as your cutter's umbilical "
                       "groans under magnetic lockdown. Inside Docking Ring 4, severed ceiling "
                       "conduits spit blue sparks over a man pinned beneath a collapsed bulkhead "
                       "strut - Dr. Aris Thorne, judging by his bloodied senior lanyard. Pale, "
                       "bioluminescent spores drift lazily out of the floor grates toward his "
                       "exposed face as the airlock pressure alarm begins to whine, " +
                       p.name + ".";
            },
            [=](const Player&) {
                std::vector<Choice> list;
                list.push_back({
                    "ENGINEER | MULTI-TOOL",
                    "Hot-wire the hydraulic jack to lift the strut cleanly and free Thorne.",
                    colEng,
                    [](const Player& p) { return p.archetype == Archetype::Engineer; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-10);
                        p.setFlag("saved_thorne", true);
                        p.addItem("Lab Access Chip");
                        log.push_back("Spliced hydraulic relay (-10 Energy) and pulled Dr. Thorne free.");
                        log.push_back("Thorne handed you his [Lab Access Chip].");
                        return SceneId::Act1_Bulkhead;
                    }
                });
                list.push_back({
                    "SECURITY | PULSE BATON",
                    "Wedge your baton beneath the strut and heave Thorne clear by force.",
                    colSec,
                    [](const Player& p) { return p.archetype == Archetype::Security; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyHp(-10);
                        p.modifyEnergy(-5);
                        p.setFlag("saved_thorne", true);
                        p.addItem("Lab Access Chip");
                        log.push_back("Braced the collapsing beam (-10 HP, -5 Energy) and freed Thorne.");
                        log.push_back("Grateful, Thorne gave you his [Lab Access Chip].");
                        return SceneId::Act1_Bulkhead;
                    }
                });
                list.push_back({
                    "XENOBIOLOGIST | BIO-SCANNER",
                    "Scan the drifting spores, inject a stimulant, and extract Thorne safely.",
                    colXen,
                    [](const Player& p) { return p.archetype == Archetype::Xenobiologist; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-10);
                        p.setFlag("saved_thorne", true);
                        p.setFlag("scanned_spores", true);
                        p.addItem("Lab Access Chip");
                        log.push_back("Bio-Scanner: Spores emit structured neural harmonics (-10 Energy).");
                        log.push_back("Stabilized Thorne and received his [Lab Access Chip].");
                        return SceneId::Act1_Bulkhead;
                    }
                });
                list.push_back({
                    "RISKY RESCUE",
                    "Heave the jagged strut bare-handed to save Thorne without specialized tools.",
                    colNeu,
                    nullptr,
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyHp(-25);
                        p.modifyEnergy(-15);
                        p.setFlag("saved_thorne", true);
                        p.addItem("Lab Access Chip");
                        log.push_back("Jagged steel tore your suit seals (-25 HP, -15 Energy), freeing Thorne.");
                        log.push_back("He slipped a [Lab Access Chip] into your gauntlet.");
                        return SceneId::Act1_Bulkhead;
                    }
                });
                list.push_back({
                    "ABANDON",
                    "Leave Thorne behind and sprint through the inner hatch before spores reach you.",
                    colDoom,
                    nullptr,
                    [](Player& p, std::vector<std::string>& log) {
                        p.setFlag("saved_thorne", false);
                        log.push_back("You turned from Thorne's cries and bolted through the hatch unscathed.");
                        return SceneId::Act1_Bulkhead;
                    }
                });
                return list;
            });

        scenes_[SceneId::Act1_Bulkhead] = Scene(
            SceneId::Act1_Bulkhead,
            "ACT I: THE BREACH",
            "Spine Junction B - Quarantine Gate",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                if (p.hasFlag("saved_thorne")) {
                    oss << "Thorne limps at your shoulder, whispering that the station AI, VESPERS, "
                           "locked down the lower decks the moment Project Lazarus tore open. ";
                } else {
                    oss << "Only the hiss of your suit scrubber answers you as you reach Spine "
                           "Junction B alone. ";
                }
                oss << "Ahead, a massive blast bulkhead hangs half-wedged over a corridor thick "
                       "with shimmering violet mist rising from Hydroponics. Beside the gate, a "
                       "tamper-wired lockdown console blinks crimson - forcing it carelessly will "
                       "wake the deck's automated security grid.";
                return oss.str();
            },
            [=](const Player&) {
                std::vector<Choice> list;
                list.push_back({
                    "ENGINEER | MULTI-TOOL",
                    "Spoof the firmware and drop the blast bulkhead without tripping alarms.",
                    colEng,
                    [](const Player& p) { return p.archetype == Archetype::Engineer; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-10);
                        p.setFlag("sealed_bulkhead", true);
                        p.setFlag("alarm_triggered", false);
                        log.push_back("Firmware spoofed (-10 Energy). Bulkhead sealed silently.");
                        return SceneId::Act2_MedBay;
                    }
                });
                list.push_back({
                    "SECURITY | PULSE BATON",
                    "Smash the emergency manual release to drop the bulkhead fast (trips alarm).",
                    colSec,
                    [](const Player& p) { return p.archetype == Archetype::Security; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-10);
                        p.setFlag("sealed_bulkhead", true);
                        p.setFlag("alarm_triggered", true);
                        log.push_back("Manual override shattered (-10 Energy). Bulkhead sealed the mist.");
                        log.push_back("ALERT: Tamper sirens shriek! Hunter-Drones awakened.");
                        return SceneId::Act2_MedBay;
                    }
                });
                list.push_back({
                    "XENOBIOLOGIST | BIO-SCANNER",
                    "Sample the violet mist into a vial, then slip past without touching the gate.",
                    colXen,
                    [](const Player& p) { return p.archetype == Archetype::Xenobiologist; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-10);
                        p.setFlag("sealed_bulkhead", false);
                        p.setFlag("alarm_triggered", false);
                        p.addItem("Lattice Spore Vial");
                        log.push_back("Bottled [Lattice Spore Vial] (-10 Energy). Security stayed dormant.");
                        return SceneId::Act2_MedBay;
                    }
                });
                list.push_back({
                    "SEAL MANUALLY",
                    "Pull the exposed manual lever to seal the bulkhead (triggers security grid).",
                    colComp,
                    nullptr,
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-5);
                        p.setFlag("sealed_bulkhead", true);
                        p.setFlag("alarm_triggered", true);
                        log.push_back("Bulkhead crashed shut (-5 Energy), trapping the violet mist.");
                        log.push_back("ALERT: Security strobes flare! Drones are now hunting.");
                        return SceneId::Act2_MedBay;
                    }
                });
                list.push_back({
                    "SLIP THROUGH",
                    "Duck silently beneath the half-open gate without touching the console.",
                    colNeu,
                    nullptr,
                    [](Player& p, std::vector<std::string>& log) {
                        p.setFlag("sealed_bulkhead", false);
                        p.setFlag("alarm_triggered", false);
                        log.push_back("You slipped beneath the gate quietly, leaving the corridor unsealed.");
                        return SceneId::Act2_MedBay;
                    }
                });
                return list;
            });

        // ---------------------------------------------------------------------
        // ACT II: THE QUIET DECKS
        // ---------------------------------------------------------------------
        scenes_[SceneId::Act2_MedBay] = Scene(
            SceneId::Act2_MedBay,
            "ACT II: THE QUIET DECKS",
            "Cryo-Med Bay",
            [](Player& p, std::vector<std::string>& log) {
                if (p.hasFlag("entered_act2_medbay")) return;
                p.setFlag("entered_act2_medbay", true);
                if (!p.hasFlag("sealed_bulkhead")) {
                    if (p.archetype == Archetype::Xenobiologist) {
                        p.modifyHp(-5);
                        log.push_back("CONSEQUENCE: Unsealed bulkhead! Spores seeped in (-5 HP with rebreather).");
                    } else {
                        p.modifyHp(-15);
                        log.push_back("CONSEQUENCE: Unsealed bulkhead! Toxic spores flooded Med-Bay (-15 HP).");
                    }
                } else {
                    log.push_back("CONSEQUENCE: Your sealed bulkhead kept Cryo-Med sterile and spore-free.");
                }
            },
            [](const Player& p) {
                std::ostringstream oss;
                if (p.hasFlag("sealed_bulkhead")) {
                    oss << "Cryo-Med's air is crisp and clean behind your sealed quarantine line. ";
                } else {
                    oss << "Ribbons of violet mist curl beneath flickering surgical lamps, "
                           "stinging your lungs with copper-sweet static. ";
                }
                if (p.hasFlag("saved_thorne")) {
                    oss << "Dr. Thorne collapses onto an exam table and keys his Lab Chip into a "
                           "wall drawer, exposing emergency stims while eyeing the frosted hall. ";
                } else {
                    oss << "A dead technician in a scorched lab coat leans against a locked "
                           "surgical cabinet beside a blinking medical terminal. ";
                }
                if (p.hasFlag("alarm_triggered")) {
                    oss << "Outside the reinforced glass, twin red targeting lasers sweep past - an "
                           "armed Hunter-Drone is patrolling toward the Server Vault.";
                } else {
                    oss << "Beyond the glass, the corridor lies dead silent, giving you a brief "
                           "window before reaching the Server Vault.";
                }
                return oss.str();
            },
            [=](const Player&) {
                std::vector<Choice> list;
                list.push_back({
                    "ALLY | DR. THORNE",
                    "Press Thorne for the truth about Project Lazarus and claim his unlocked supplies.",
                    colItem,
                    [](const Player& p) { return p.hasFlag("saved_thorne"); },
                    [](Player& p, std::vector<std::string>& log) {
                        p.setFlag("knows_lazarus_truth", true);
                        p.addItem("Cryo-Stimpack");
                        log.push_back("Thorne confesses: the Lattice trapped the crew's living minds in crystal.");
                        log.push_back("Acquired [Cryo-Stimpack].");
                        return SceneId::Act2_ServerVault;
                    }
                });
                list.push_back({
                    "ENGINEER | MULTI-TOOL",
                    "Crack the dead technician's terminal and decrypt the surgical cabinet.",
                    colEng,
                    [](const Player& p) {
                        return !p.hasFlag("saved_thorne") && p.archetype == Archetype::Engineer;
                    },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-15);
                        p.setFlag("knows_lazarus_truth", true);
                        p.addItem("Cryo-Stimpack");
                        p.addItem("Lab Access Chip");
                        log.push_back("Decrypted logs (-15 Energy): Project Lazarus digitized the crew's minds.");
                        log.push_back("Recovered [Cryo-Stimpack] and [Lab Access Chip].");
                        return SceneId::Act2_ServerVault;
                    }
                });
                list.push_back({
                    "SECURITY | PULSE BATON",
                    "Shear open the locked surgical cabinet with your baton.",
                    colSec,
                    [](const Player& p) {
                        return !p.hasFlag("saved_thorne") && p.archetype == Archetype::Security;
                    },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyEnergy(-10);
                        p.addItem("Cryo-Stimpack");
                        log.push_back("Cabinet pried open (-10 Energy). Acquired [Cryo-Stimpack].");
                        return SceneId::Act2_ServerVault;
                    }
                });
                list.push_back({
                    "XENOBIOLOGIST | BIO-SCANNER",
                    "Decode the neural wall scans and synthesize an Anti-Resonance Serum.",
                    colXen,
                    [](const Player& p) { return p.archetype == Archetype::Xenobiologist; },
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyHp(15);
                        p.modifyEnergy(10);
                        p.setFlag("synthesized_serum", true);
                        p.setFlag("knows_lazarus_truth", true);
                        p.addItem("Anti-Resonance Serum");
                        log.push_back("Neural scan decoded: minds are preserved in resonance stasis.");
                        log.push_back("Crafted [Anti-Resonance Serum] and applied a dose (+15 HP, +10 Energy).");
                        return SceneId::Act2_ServerVault;
                    }
                });
                list.push_back({
                    "FIELD TRIAGE",
                    "Patch your suit with field bandages (+10 HP) and move to the Server Vault.",
                    colNeu,
                    nullptr,
                    [](Player& p, std::vector<std::string>& log) {
                        p.modifyHp(10);
                        log.push_back("Applied field bandages (+10 HP) and moved to the Server Vault.");
                        return SceneId::Act2_ServerVault;
                    }
                });
                return list;
            });

        scenes_[SceneId::Act2_ServerVault] = Scene(
            SceneId::Act2_ServerVault,
            "ACT II: THE QUIET DECKS",
            "VESPERS Server Vault",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                if (p.hasFlag("alarm_triggered")) {
                    oss << "An armored Hunter-Drone drops from the gantry as you enter, twin "
                           "targeting lasers locking onto your chest while VESPERS's cold voice "
                           "declares you an unauthorized contagion. ";
                } else {
                    oss << "The Vault's amber optic core tracks you silently, and VESPERS speaks "
                           "through cracked speakers - offering safe passage to the Reactor if you "
                           "leave the Blackbox Archive untouched. ";
                }
                if (p.hasFlag("saved_thorne")) {
                    oss << "Thorne presses himself behind a server rack, urging you to seize the "
                           "Blackbox Cipher before VESPERS purges the truth.";
                } else {
                    oss << "Rows of cryo-cooled memory blades hum around the central Blackbox rack, "
                           "awaiting an override.";
                }
                return oss.str();
            },
            [=](const Player& p) {
                std::vector<Choice> list;
                if (p.hasFlag("alarm_triggered")) {
                    list.push_back({
                        "SECURITY | PULSE BATON",
                        "Charge the Hunter-Drone and shatter its optic core to seize the Blackbox.",
                        colSec,
                        [](const Player& pl) { return pl.archetype == Archetype::Security; },
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyHp(-10);
                            pl.modifyEnergy(-15);
                            pl.setFlag("destroyed_drone", true);
                            pl.setFlag("has_blackbox", true);
                            pl.addItem("Blackbox Cipher");
                            log.push_back("Shattered the Hunter-Drone (-10 HP, -15 Energy).");
                            log.push_back("Recovered [Blackbox Cipher] from the Vault rack.");
                            return SceneId::Act3_Approach;
                        }
                    });
                    list.push_back({
                        "ENGINEER | MULTI-TOOL",
                        "Hijack the drone's IFF transponder and dump the unredacted Blackbox.",
                        colEng,
                        [](const Player& pl) { return pl.archetype == Archetype::Engineer; },
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyEnergy(-20);
                            pl.setFlag("hijacked_drone", true);
                            pl.setFlag("has_blackbox", true);
                            pl.addItem("Blackbox Cipher");
                            log.push_back("Overrode drone IFF (-20 Energy) and downloaded [Blackbox Cipher].");
                            return SceneId::Act3_Approach;
                        }
                    });
                    list.push_back({
                        "XENOBIOLOGIST | BIO-SCANNER",
                        "Blind the drone with a cryo-flare and recover the Blackbox harmonic logs.",
                        colXen,
                        [](const Player& pl) { return pl.archetype == Archetype::Xenobiologist; },
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyHp(-10);
                            pl.modifyEnergy(-15);
                            pl.setFlag("has_blackbox", true);
                            pl.setFlag("decoded_harmonic", true);
                            pl.addItem("Blackbox Cipher");
                            log.push_back("Blinded drone (-10 HP, -15 Energy) and recovered [Blackbox Cipher].");
                            return SceneId::Act3_Approach;
                        }
                    });
                    list.push_back({
                        "EVADE FIRE",
                        "Sprint through crossfire into the Reactor Lift without the Blackbox.",
                        colDoom,
                        nullptr,
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyHp(-30);
                            pl.modifyEnergy(-15);
                            log.push_back("Flechette fire grazed your armor as you escaped (-30 HP, -15 Energy).");
                            return SceneId::Act3_Approach;
                        }
                    });
                } else {
                    list.push_back({
                        "ENGINEER | MULTI-TOOL",
                        "Tap VESPERS's cold-storage bus silently and copy the Blackbox Cipher.",
                        colEng,
                        [](const Player& pl) { return pl.archetype == Archetype::Engineer; },
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyEnergy(-15);
                            pl.setFlag("has_blackbox", true);
                            pl.addItem("Blackbox Cipher");
                            log.push_back("Silent extraction complete (-15 Energy). Acquired [Blackbox Cipher].");
                            return SceneId::Act3_Approach;
                        }
                    });
                    list.push_back({
                        "XENOBIOLOGIST | BIO-SCANNER",
                        "Cross-reference VESPERS logs to decode the Lattice SOS harmonic.",
                        colXen,
                        [](const Player& pl) { return pl.archetype == Archetype::Xenobiologist; },
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyEnergy(-15);
                            pl.setFlag("has_blackbox", true);
                            pl.setFlag("decoded_harmonic", true);
                            pl.addItem("Blackbox Cipher");
                            log.push_back("Harmonic frequency decoded (-15 Energy)! Acquired [Blackbox Cipher].");
                            return SceneId::Act3_Approach;
                        }
                    });
                    list.push_back({
                        "SECURITY | PULSE BATON",
                        "Threaten VESPERS's coolant core to force Admin Override and Blackbox access.",
                        colSec,
                        [](const Player& pl) { return pl.archetype == Archetype::Security; },
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.modifyEnergy(-10);
                            pl.setFlag("intimidated_vespers", true);
                            pl.setFlag("has_blackbox", true);
                            pl.addItem("Admin Override Key");
                            pl.addItem("Blackbox Cipher");
                            log.push_back("VESPERS yielded (-10 Energy): [Admin Override Key] & [Blackbox Cipher].");
                            return SceneId::Act3_Approach;
                        }
                    });
                    list.push_back({
                        "TRUCE",
                        "Accept VESPERS's truce: leave the Blackbox and take the executive lift (+15 Energy).",
                        colNeu,
                        nullptr,
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.setFlag("vespers_truce", true);
                            pl.modifyEnergy(15);
                            log.push_back("VESPERS opened the executive lift and refreshed oxygen (+15 Energy).");
                            return SceneId::Act3_Approach;
                        }
                    });
                }

                if (p.hasItem("Cryo-Stimpack") && p.hp < p.maxHp) {
                    list.push_back({
                        "ITEM | CRYO-STIMPACK",
                        "Inject your Cryo-Stimpack now (+35 HP, +10 Energy) before moving on.",
                        colItem,
                        nullptr,
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.removeItem("Cryo-Stimpack");
                            pl.modifyHp(35);
                            pl.modifyEnergy(10);
                            log.push_back("Used [Cryo-Stimpack] (+35 HP, +10 Energy).");
                            return SceneId::Act2_ServerVault;
                        }
                    });
                }
                return list;
            });

        // ---------------------------------------------------------------------
        // ACT III: THE RESONANCE CHAMBER
        // ---------------------------------------------------------------------
        scenes_[SceneId::Act3_Approach] = Scene(
            SceneId::Act3_Approach,
            "ACT III: THE RESONANCE CHAMBER",
            "Reactor Spine Catwalk",
            [](Player& p, std::vector<std::string>& log) {
                if (p.hasFlag("entered_act3_approach")) return;
                p.setFlag("entered_act3_approach", true);
                if (p.hasFlag("sealed_bulkhead")) {
                    if (p.archetype == Archetype::Engineer) {
                        p.modifyEnergy(-5);
                        log.push_back("CONSEQUENCE: Sealed bulkhead forced hot detour (-5 Energy with suit venting).");
                    } else {
                        p.modifyEnergy(-15);
                        log.push_back("CONSEQUENCE: Bulkhead quarantine forced a climb through steam vents (-15 Energy).");
                    }
                } else {
                    log.push_back("The unsealed turbolift carried you down past humming crystal tendrils.");
                }
            },
            [](const Player& p) {
                std::ostringstream oss;
                oss << "Below the catwalk, the magnetar's tidal field bends the station's steel "
                       "ribs with a low, bone-deep thrum. ";
                if (p.hasFlag("saved_thorne")) {
                    oss << "Thorne grips the railing, confessing he triggered the Lazarus "
                           "resonance himself to keep his dying daughter's mind alive inside the "
                           "crystal matrix. ";
                } else {
                    oss << "Over the intercom, VESPERS replays Thorne's final log: he triggered the "
                           "resonance deliberately to preserve his daughter's dying neural imprint. ";
                }
                oss << "Ahead, the blast doors to the Neural Core pulse amber beside a volatile "
                       "coolant manifold and an emergency ordnance locker.";
                return oss.str();
            },
            [=](const Player& p) {
                std::vector<Choice> list;
                list.push_back({
                    "ENGINEER | MULTI-TOOL",
                    "Stabilize the auxiliary coolant ring to extend the core meltdown margin.",
                    colEng,
                    [](const Player& pl) { return pl.archetype == Archetype::Engineer; },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyEnergy(-10);
                        pl.setFlag("stabilized_coolant", true);
                        log.push_back("Coolant pressure balanced (-10 Energy). Meltdown window extended.");
                        return SceneId::Act3_NeuralCore;
                    }
                });
                list.push_back({
                    "SECURITY | PULSE BATON",
                    "Pry open the emergency ordnance locker to claim a Thermal Charge.",
                    colSec,
                    [](const Player& pl) { return pl.archetype == Archetype::Security; },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyEnergy(-10);
                        pl.addItem("Thermal Charge");
                        log.push_back("Locker breached (-10 Energy). Acquired [Thermal Charge].");
                        return SceneId::Act3_NeuralCore;
                    }
                });
                list.push_back({
                    "XENOBIOLOGIST | BIO-SCANNER",
                    "Tune into the wall tendrils to map the Lattice's peaceful neural syntax.",
                    colXen,
                    [](const Player& pl) { return pl.archetype == Archetype::Xenobiologist; },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyEnergy(-10);
                        pl.setFlag("decoded_harmonic", true);
                        pl.setFlag("lattice_empathy", true);
                        log.push_back("Harmonic syntax mapped (-10 Energy). Lattice recognizes non-hostile intent.");
                        return SceneId::Act3_NeuralCore;
                    }
                });
                list.push_back({
                    "CLUE | BLACKBOX + TRUTH",
                    "Synthesize the Zero-Point Harmonic Key from Thorne's confession and the Blackbox.",
                    colTrue,
                    [](const Player& pl) {
                        return pl.hasFlag("has_blackbox") && pl.hasFlag("knows_lazarus_truth");
                    },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyEnergy(-10);
                        pl.setFlag("decoded_harmonic", true);
                        pl.setFlag("zero_point_key", true);
                        log.push_back("Cross-referenced logs unlocked the [Zero-Point Harmonic Key] (-10 Energy)!");
                        return SceneId::Act3_NeuralCore;
                    }
                });
                if (p.hasItem("Cryo-Stimpack") && p.hp < p.maxHp) {
                    list.push_back({
                        "ITEM | CRYO-STIMPACK",
                        "Inject your Cryo-Stimpack (+35 HP, +10 Energy) before entering the Core.",
                        colItem,
                        nullptr,
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.removeItem("Cryo-Stimpack");
                            pl.modifyHp(35);
                            pl.modifyEnergy(10);
                            log.push_back("Used [Cryo-Stimpack] (+35 HP, +10 Energy).");
                            return SceneId::Act3_Approach;
                        }
                    });
                }
                list.push_back({
                    "ADVANCE",
                    "Conserve your strength and step straight into the Neural Core.",
                    colNeu,
                    nullptr,
                    [](Player&, std::vector<std::string>& log) {
                        log.push_back("You steadied your breathing and stepped into the Neural Core.");
                        return SceneId::Act3_NeuralCore;
                    }
                });
                return list;
            });

        scenes_[SceneId::Act3_NeuralCore] = Scene(
            SceneId::Act3_NeuralCore,
            "ACT III: THE RESONANCE CHAMBER",
            "The Lazarus Lattice",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                oss << "A towering spire of singing amethyst crystal floats inside the magnetic "
                       "ring, threading golden filaments into forty suspended cryo-pods. Inside "
                       "the frost-rimmed glass, the crew's eyes flicker with living neural light - "
                       "prisoners inside a shared resonant dream. VESPERS warns that orbital decay "
                       "reaches criticality in three minutes";
                if (p.hasFlag("stabilized_coolant")) {
                    oss << ", though your stabilized coolant buys extra margin. ";
                } else {
                    oss << " as heat alarms scream across the chamber. ";
                }
                oss << "The Lattice turns its blinding harmonic pulse directly toward your mind.";
                return oss.str();
            },
            [=](const Player&) {
                std::vector<Choice> list;
                list.push_back({
                    "ENGINEER | MULTI-TOOL",
                    "Wire the Lattice into the Escape Shuttle's Ark Quantum Buffer.",
                    colEng,
                    [](const Player& pl) { return pl.archetype == Archetype::Engineer; },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyEnergy(-20);
                        pl.setFlag("ark_buffered", true);
                        pl.addItem("Ark Quantum Buffer");
                        log.push_back("Backed up 40 minds into [Ark Quantum Buffer] (-20 Energy).");
                        return SceneId::Act4_Evacuation;
                    }
                });
                list.push_back({
                    "SECURITY | PULSE BATON",
                    "Rig the reactor scram charges to vaporize the Lattice cleanly on launch.",
                    colSec,
                    [](const Player& pl) { return pl.archetype == Archetype::Security; },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyHp(-15);
                        pl.modifyEnergy(-15);
                        pl.setFlag("core_rigged_to_blow", true);
                        log.push_back("Scram charges armed (-15 HP, -15 Energy).");
                        return SceneId::Act4_Evacuation;
                    }
                });
                list.push_back({
                    "XENOBIOLOGIST | BIO-SCANNER",
                    "Attune the Zero-Point Harmonic Key directly with the singing crystal.",
                    colXen,
                    [](const Player& pl) { return pl.archetype == Archetype::Xenobiologist; },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyEnergy(-15);
                        pl.setFlag("decoded_harmonic", true);
                        pl.setFlag("zero_point_key", true);
                        if (pl.hasItem("Anti-Resonance Serum")) {
                            log.push_back("Anti-Resonance Serum shielded your mind; locked [Zero-Point Key] (-15 Energy).");
                        } else {
                            pl.modifyHp(-10);
                            log.push_back("Resonance seared your nerves (-10 HP, -15 Energy), locking [Zero-Point Key].");
                        }
                        return SceneId::Act4_Evacuation;
                    }
                });
                list.push_back({
                    "ALLY | HARVEST SHARD",
                    "Let Thorne lower dampers so you can wrench free a priceless Lattice Core Shard.",
                    colComp,
                    [](const Player& pl) { return pl.hasFlag("saved_thorne"); },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyHp(-10);
                        pl.setFlag("harvested_shard", true);
                        pl.addItem("Lattice Core Shard");
                        log.push_back("Wrenched free a [Lattice Core Shard] (-10 HP) as cryo-pods flickered.");
                        return SceneId::Act4_Evacuation;
                    }
                });
                list.push_back({
                    "ITEM | THERMAL CHARGE",
                    "Plant your Thermal Charge on the main magnetic pylon.",
                    colItem,
                    [](const Player& pl) { return pl.hasItem("Thermal Charge"); },
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.removeItem("Thermal Charge");
                        pl.modifyEnergy(-10);
                        pl.setFlag("core_rigged_to_blow", true);
                        log.push_back("Thermal Charge armed on a 90-second fuse (-10 Energy).");
                        return SceneId::Act4_Evacuation;
                    }
                });
                list.push_back({
                    "PUSH THROUGH",
                    "Force your way past the blinding pulse toward the Escape Pod Gantry.",
                    colNeu,
                    nullptr,
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.modifyHp(-20);
                        pl.modifyEnergy(-15);
                        log.push_back("Psychic static hammered your skull as you bolted (-20 HP, -15 Energy).");
                        return SceneId::Act4_Evacuation;
                    }
                });
                return list;
            });

        // ---------------------------------------------------------------------
        // ACT IV: EVACUATION & RECKONING
        // ---------------------------------------------------------------------
        scenes_[SceneId::Act4_Evacuation] = Scene(
            SceneId::Act4_Evacuation,
            "ACT IV: EVACUATION & RECKONING",
            "Escape Pod Gantry",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                oss << "Klaxons hammer the gantry as the magnetar's gravity shears away outer hull "
                       "plates behind you. Your cutter Kestrel sits poised at the airlock, clamps "
                       "smoking under final purge pressure. ";
                if (p.hasFlag("saved_thorne")) {
                    if (p.hasFlag("harvested_shard")) {
                        oss << "Thorne stares wildly at the glowing Lattice Shard in your hand, torn "
                               "between rescuing the dreamers and saving himself. ";
                    } else {
                        oss << "Thorne braces the manual clamp lever, waiting on your final command "
                               "as the Lattice's song echoes up the shaft. ";
                    }
                } else {
                    oss << "VESPERS's last broadcast offers a stark binary: purge the station "
                           "cleanly, or lock corporate salvage and leave the sleeping crew behind. ";
                }
                if (isSecretUnlocked(p)) {
                    oss << "Yet your scanner and recovered logs reveal a third equation humming in "
                           "perfect phase with the magnetar's pulse.";
                }
                return oss.str();
            },
            [=](const Player& p) {
                std::vector<Choice> list;
                if (isSecretUnlocked(p)) {
                    list.push_back({
                        "SECRET TRUE PATH",
                        "Synchronize the Zero-Point Harmonic to transmit all minds to safety and stabilize Erebus-9.",
                        colTrue,
                        nullptr,
                        [](Player& pl, std::vector<std::string>& log) {
                            pl.setFlag("ending_secret_chosen", true);
                            log.push_back("You bridged the Ark channel directly into the magnetar harmonic.");
                            return SceneId::Ending_SecretTrue;
                        }
                    });
                }
                list.push_back({
                    "HEROIC ESCAPE",
                    "Trigger a clean reactor purge, save survivors/data, and blast clear of Erebus-9.",
                    colHero,
                    nullptr,
                    [](Player& pl, std::vector<std::string>& log) {
                        const bool hasPrep = pl.hasFlag("core_rigged_to_blow") ||
                                             pl.hasFlag("stabilized_coolant") ||
                                             pl.hasFlag("ark_buffered") ||
                                             pl.hasItem("Admin Override Key") ||
                                             pl.hasItem("Lab Access Chip");
                        if (hasPrep || (pl.hp >= 35 && pl.energy >= 25)) {
                            if (!hasPrep) {
                                pl.modifyHp(-25);
                                pl.modifyEnergy(-20);
                            }
                            log.push_back("You jammed the purge breaker open and lunged into the Kestrel!");
                            return SceneId::Ending_Heroic;
                        }
                        pl.modifyHp(-pl.hp);
                        pl.setFlag("doom_by_overexertion", true);
                        log.push_back("Exhausted and unequipped, you collapsed beneath the failing clamps.");
                        return SceneId::Ending_Doom;
                    }
                });
                list.push_back({
                    "MORAL COMPROMISE",
                    "Seal the blast doors on Research Wing Zero and escape with corporate salvage alone.",
                    colComp,
                    nullptr,
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.setFlag("ending_compromise_chosen", true);
                        log.push_back("You slammed the quarantine bulkheads shut on the crew and fired thrusters.");
                        return SceneId::Ending_Compromise;
                    }
                });
                list.push_back({
                    "SURRENDER",
                    "Stay behind in the gantry and open your visor to the Lazarus Lattice's song.",
                    colDoom,
                    nullptr,
                    [](Player& pl, std::vector<std::string>& log) {
                        pl.setFlag("doom_by_surrender", true);
                        log.push_back("You unlatched your helmet seals as golden crystal crept across the deck.");
                        return SceneId::Ending_Doom;
                    }
                });
                return list;
            });

        // ---------------------------------------------------------------------
        // FOUR GENUINELY DIFFERENT ENDINGS
        // ---------------------------------------------------------------------
        scenes_[SceneId::Ending_Heroic] = Scene(
            SceneId::Ending_Heroic,
            "ENDING I OF IV",
            "HEROIC ESCAPE - Into the Cold Light",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                oss << "The Kestrel tears free from Docking Ring 4 seconds before Erebus-9's core "
                       "implodes in a silent ring of blue Cherenkov fire. ";
                if (p.hasFlag("saved_thorne")) {
                    oss << "Across the cockpit, Dr. Thorne weeps quietly into his hands, alive to "
                           "answer for Project Lazarus before the Tribunal. ";
                } else {
                    oss << "Though no living crew walked out with you, the quarantine held - no "
                           "parasitic resonance will ever reach the inner colonies. ";
                }
                if (p.hasFlag("ark_buffered")) {
                    oss << "Best of all, your Ark Quantum Buffer hums steadily on the console, "
                           "carrying forty preserved minds safely home toward restoration.";
                } else {
                    oss << "You set course for the nearest beacon, bruised and scarred, knowing you "
                           "ended the nightmare before it could spread.";
                }
                return oss.str();
            },
            nullptr,
            true);

        scenes_[SceneId::Ending_Compromise] = Scene(
            SceneId::Ending_Compromise,
            "ENDING II OF IV",
            "MORAL COMPROMISE - The Golden Cage",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                oss << "You slam the bulkhead interlocks shut, severing the sleeping crew's life "
                       "support to guarantee a clean umbilical separation. ";
                if (p.hasFlag("harvested_shard")) {
                    oss << "On the copilot seat, the stolen Lattice Core Shard pulses like an "
                           "amber heart - worth enough corporate credit to buy a moon, bought with "
                           "forty silent lives. ";
                } else if (p.hasFlag("vespers_truce")) {
                    oss << "VESPERS's encrypted NDA clearance flashes across your nav-screen, wiping "
                           "the incident logs in exchange for your silence and an immediate payout. ";
                } else {
                    oss << "Even as Erebus-9 vanishes behind you into the magnetar's glare, the "
                           "salvage telemetry guarantees your fortune and your quiet complicity. ";
                }
                oss << "You survive comfortably - yet whenever your comms hit static, you still hear "
                       "faint voices knocking from inside the glass.";
                return oss.str();
            },
            nullptr,
            true);

        scenes_[SceneId::Ending_Doom] = Scene(
            SceneId::Ending_Doom,
            "ENDING III OF IV",
            "TRAGIC DOOM - Echoes in the Static",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                if (p.hasFlag("doom_by_surrender")) {
                    oss << "You let the Kestrel's hatch lock behind you and unseal your visor, "
                           "inhaling the warm, copper-sweet light of the Lattice. ";
                } else if (p.hasFlag("doom_by_overexertion")) {
                    oss << "Your battered body gives out yards from the cockpit; the emergency "
                           "clamps never release as superheated plasma floods the gantry. ";
                } else if (p.energy <= 0) {
                    oss << "Your suit reserves flatline to zero, plunging your visor dark as frost "
                           "and violet crystal creep across your immobilized limbs. ";
                } else {
                    oss << "Your wounds finally overwhelm you, and you collapse onto the cold "
                           "decking while Erebus-9 slips past the magnetar's point of no return. ";
                }
                oss << "Within minutes, amethyst filaments thread gently into your cortex, "
                       "binding one more ghost into the dreaming station before Erebus-9 plunges "
                       "into Theta-4 - leaving only a faint, repeating distress ping in the dark.";
                return oss.str();
            },
            nullptr,
            true);

        scenes_[SceneId::Ending_SecretTrue] = Scene(
            SceneId::Ending_SecretTrue,
            "ENDING IV OF IV (SECRET TRUE ENDING)",
            "HARMONIC SINGULARITY - A Beacon in the Dark",
            nullptr,
            [](const Player& p) {
                std::ostringstream oss;
                oss << "Instead of fleeing or detonating the core, you phase-lock the Zero-Point "
                       "Harmonic Key into the gantry transceiver, turning Erebus-9's dying magnetar "
                       "field into a colossal carrier wave. ";
                if (p.hasFlag("saved_thorne")) {
                    oss << "Thorne watches in breathless awe as his daughter's neural signature - and "
                           "all forty trapped crew - translate cleanly out of failing crystal into "
                           "coherent light beamed straight toward human relays. ";
                } else {
                    oss << "All forty captive minds dissolve out of failing crystal into pure, "
                           "coherent data-light, streaming safely across the void toward human relays. ";
                }
                oss << "The Lattice settles into a quiet, non-lethal amber glow as your cutter "
                       "lifts clear, transforming Erebus-9 from a tomb into humanity's first "
                       "living harmonic lighthouse.";
                return oss.str();
            },
            nullptr,
            true);
    }
};

// ============================================================================
// WIN32 DOUBLE-BUFFERED GUI RENDERER & INTERACTIVE CONTROLLER
// ============================================================================

struct HitRegion {
    RECT rect{};
    int actionId = -1;
};

class GuiWindow {
public:
    bool create(HINSTANCE hInst) {
        hInst_ = hInst;
        initFonts();

        WNDCLASSEXA wc{};
        wc.cbSize = sizeof(WNDCLASSEXA);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &GuiWindow::wndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "Erebus9WindowClass";

        if (!RegisterClassExA(&wc)) {
            return false;
        }

        const int desiredW = 1140;
        const int desiredH = 740;
        RECT rc{0, 0, desiredW, desiredH};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

        const int winW = rc.right - rc.left;
        const int winH = rc.bottom - rc.top;
        const int screenW = GetSystemMetrics(SM_CXSCREEN);
        const int screenH = GetSystemMetrics(SM_CYSCREEN);
        const int posX = std::max(0, (screenW - winW) / 2);
        const int posY = std::max(0, (screenH - winH) / 2);

        hwnd_ = CreateWindowExA(
            0,
            wc.lpszClassName,
            "EREBUS-9: The Lazarus Lattice  [Dark Sci-Fi Adventure]",
            WS_OVERLAPPEDWINDOW,
            posX,
            posY,
            winW,
            winH,
            nullptr,
            nullptr,
            hInst,
            this);

        if (!hwnd_) {
            return false;
        }

        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        SetTimer(hwnd_, 1, 50, nullptr);
        return true;
    }

    int messageLoop() {
        MSG msg{};
        while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

    ~GuiWindow() {
        if (fontTitle_) DeleteObject(fontTitle_);
        if (fontHeading_) DeleteObject(fontHeading_);
        if (fontBody_) DeleteObject(fontBody_);
        if (fontSmall_) DeleteObject(fontSmall_);
        if (fontMono_) DeleteObject(fontMono_);
    }

private:
    enum ActionIds {
        ACT_CALLSIGN_FOCUS = 1000,
        ACT_PICK_ENGINEER = 1001,
        ACT_PICK_SECURITY = 1002,
        ACT_PICK_XENO = 1003,
        ACT_NEW_RUN_HEADER = 1004,
        ACT_CHOICE_BASE = 2000
    };

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    GameWorld world_;
    std::string callsignInput_ = "Vance";
    bool callsignFocused_ = false;
    int animTick_ = 0;
    int hoveredAction_ = -1;
    std::vector<HitRegion> hitRegions_;

    HFONT fontTitle_ = nullptr;
    HFONT fontHeading_ = nullptr;
    HFONT fontBody_ = nullptr;
    HFONT fontSmall_ = nullptr;
    HFONT fontMono_ = nullptr;

    void initFonts() {
        fontTitle_ = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
        fontHeading_ = CreateFontA(18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
        fontBody_ = CreateFontA(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
        fontSmall_ = CreateFontA(13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
        fontMono_ = CreateFontA(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    }

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        GuiWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
            self = static_cast<GuiWindow*>(cs->lpCreateParams);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<GuiWindow*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        }
        if (self) {
            return self->handleMessage(hwnd, msg, wParam, lParam);
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

    LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_TIMER:
                ++animTick_;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;

            case WM_ERASEBKGND:
                return 1;

            case WM_GETMINMAXINFO: {
                auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
                mmi->ptMinTrackSize.x = 1000;
                mmi->ptMinTrackSize.y = 660;
                return 0;
            }

            case WM_MOUSEMOVE: {
                POINT pt{static_cast<int>(static_cast<short>(LOWORD(lParam))),
                         static_cast<int>(static_cast<short>(HIWORD(lParam)))};
                int found = -1;
                for (const auto& r : hitRegions_) {
                    if (PtInRect(&r.rect, pt)) {
                        found = r.actionId;
                        break;
                    }
                }
                if (found != hoveredAction_) {
                    hoveredAction_ = found;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                SetCursor(LoadCursor(nullptr, found != -1 ? IDC_HAND : IDC_ARROW));
                return 0;
            }

            case WM_LBUTTONDOWN: {
                POINT pt{static_cast<int>(static_cast<short>(LOWORD(lParam))),
                         static_cast<int>(static_cast<short>(HIWORD(lParam)))};
                int clicked = -1;
                for (const auto& r : hitRegions_) {
                    if (PtInRect(&r.rect, pt)) {
                        clicked = r.actionId;
                        break;
                    }
                }
                callsignFocused_ = (clicked == ACT_CALLSIGN_FOCUS);
                if (clicked >= 0 && clicked != ACT_CALLSIGN_FOCUS) {
                    triggerAction(clicked);
                } else {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_CHAR: {
                if (world_.currentSceneId() == SceneId::Title_Select && callsignFocused_) {
                    char ch = static_cast<char>(wParam);
                    if (ch == '\b') {
                        if (!callsignInput_.empty()) {
                            callsignInput_.pop_back();
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                        return 0;
                    }
                    if (ch == '\r' || ch == '\n') {
                        callsignFocused_ = false;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    if (ch >= 32 && ch <= 126 && callsignInput_.size() < 18) {
                        callsignInput_.push_back(ch);
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
                return 0;
            }

            case WM_KEYDOWN: {
                if (world_.currentSceneId() == SceneId::Title_Select && callsignFocused_) {
                    if (wParam == VK_ESCAPE) {
                        callsignFocused_ = false;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (wParam >= '1' && wParam <= '6') {
                    int idx = static_cast<int>(wParam - '1');
                    if (world_.currentSceneId() == SceneId::Title_Select) {
                        if (idx == 0) triggerAction(ACT_PICK_ENGINEER);
                        else if (idx == 1) triggerAction(ACT_PICK_SECURITY);
                        else if (idx == 2) triggerAction(ACT_PICK_XENO);
                    } else if (static_cast<std::size_t>(idx) < world_.activeChoices().size()) {
                        triggerAction(ACT_CHOICE_BASE + idx);
                    }
                    return 0;
                }
                if (wParam == 'R' && world_.currentSceneId() != SceneId::Title_Select) {
                    world_.resetToTitle();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                RECT client{};
                GetClientRect(hwnd, &client);
                const int w = std::max(1, static_cast<int>(client.right - client.left));
                const int h = std::max(1, static_cast<int>(client.bottom - client.top));

                HDC memDc = CreateCompatibleDC(hdc);
                HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
                HGDIOBJ oldBmp = SelectObject(memDc, bmp);

                renderFrame(memDc, w, h);
                BitBlt(hdc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);

                SelectObject(memDc, oldBmp);
                DeleteObject(bmp);
                DeleteDC(memDc);
                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_DESTROY:
                KillTimer(hwnd, 1);
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

    void triggerAction(int actionId) {
        if (actionId == ACT_PICK_ENGINEER) {
            world_.startNewRun(callsignInput_, Archetype::Engineer);
        } else if (actionId == ACT_PICK_SECURITY) {
            world_.startNewRun(callsignInput_, Archetype::Security);
        } else if (actionId == ACT_PICK_XENO) {
            world_.startNewRun(callsignInput_, Archetype::Xenobiologist);
        } else if (actionId == ACT_NEW_RUN_HEADER) {
            world_.resetToTitle();
        } else if (actionId >= ACT_CHOICE_BASE) {
            std::size_t idx = static_cast<std::size_t>(actionId - ACT_CHOICE_BASE);
            if (idx < world_.activeChoices().size()) {
                if (world_.currentScene().isEnding()) {
                    world_.resetToTitle();
                } else {
                    world_.selectChoice(idx);
                }
            }
        }
        hoveredAction_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ------------------------------------------------------------------------
    // DRAWING HELPERS
    // ------------------------------------------------------------------------
    static void fillRectSolid(HDC dc, const RECT& r, COLORREF color) {
        HBRUSH br = CreateSolidBrush(color);
        FillRect(dc, &r, br);
        DeleteObject(br);
    }

    static void drawRoundCard(HDC dc, const RECT& r, COLORREF fill, COLORREF border,
                              int radius = 10, int borderWidth = 1) {
        HBRUSH br = CreateSolidBrush(fill);
        HPEN pen = CreatePen(PS_SOLID, borderWidth, border);
        HGDIOBJ oldBr = SelectObject(dc, br);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBr);
        DeleteObject(pen);
        DeleteObject(br);
    }

    static void drawTextBox(HDC dc, HFONT font, const std::string& text, RECT r,
                            COLORREF color, UINT flags = DT_LEFT | DT_WORDBREAK) {
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        DrawTextA(dc, text.c_str(), static_cast<int>(text.size()), &r, flags);
        SelectObject(dc, oldFont);
    }

    static int measureTextHeight(HDC dc, HFONT font, const std::string& text, int width) {
        RECT r{0, 0, std::max(40, width), 2000};
        HGDIOBJ oldFont = SelectObject(dc, font);
        DrawTextA(dc, text.c_str(), static_cast<int>(text.size()), &r,
                  DT_CALCRECT | DT_LEFT | DT_WORDBREAK);
        SelectObject(dc, oldFont);
        return r.bottom - r.top;
    }

    // ------------------------------------------------------------------------
    // MAIN FRAME RENDERER
    // ------------------------------------------------------------------------
    void renderFrame(HDC dc, int w, int h) {
        hitRegions_.clear();

        // Deep Space Canvas
        fillRectSolid(dc, RECT{0, 0, w, h}, RGB(10, 14, 23));

        // Top Bar
        RECT topBar{16, 12, w - 16, 56};
        drawRoundCard(dc, topBar, RGB(16, 23, 36), RGB(31, 43, 62), 10, 1);

        drawTextBox(dc, fontHeading_, "EREBUS-9 // THE LAZARUS LATTICE",
                    RECT{topBar.left + 16, topBar.top + 10, topBar.left + 440, topBar.bottom},
                    RGB(226, 232, 240));

        if (world_.currentSceneId() != SceneId::Title_Select) {
            RECT btnReset{topBar.right - 130, topBar.top + 8, topBar.right - 12, topBar.bottom - 8};
            bool hov = (hoveredAction_ == ACT_NEW_RUN_HEADER);
            drawRoundCard(dc, btnReset, hov ? RGB(34, 48, 72) : RGB(22, 31, 48),
                          hov ? RGB(56, 189, 248) : RGB(51, 65, 85), 8, 1);
            drawTextBox(dc, fontSmall_, "RESTART [R]", btnReset, RGB(186, 230, 253),
                        DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            hitRegions_.push_back({btnReset, ACT_NEW_RUN_HEADER});
        } else {
            drawTextBox(dc, fontSmall_, "KEYS [1-3] OR CLICK TO BOARD",
                        RECT{topBar.right - 260, topBar.top + 13, topBar.right - 16, topBar.bottom},
                        RGB(148, 163, 184), DT_RIGHT | DT_SINGLELINE);
        }

        // Left Column (Graphics + Station Schematic + HUD)
        const int leftW = 390;
        RECT leftPanel{16, 68, 16 + leftW, h - 16};
        renderLeftColumn(dc, leftPanel);

        // Right Column (Story + Choices)
        RECT rightPanel{leftPanel.right + 16, 68, w - 16, h - 16};
        if (world_.currentSceneId() == SceneId::Title_Select) {
            renderTitleRightPanel(dc, rightPanel);
        } else {
            renderPlayRightPanel(dc, rightPanel);
        }
    }

    // ------------------------------------------------------------------------
    // LEFT COLUMN: GRAPHICAL VIEWPORT + RADAR MAP + PLAYER HUD
    // ------------------------------------------------------------------------
    void renderLeftColumn(HDC dc, const RECT& area) {
        // 1. Graphical Scene Viewport
        RECT artBox{area.left, area.top, area.right, area.top + 245};
        drawRoundCard(dc, artBox, RGB(7, 10, 18), RGB(38, 53, 77), 12, 1);
        renderSceneViewport(dc, artBox);

        // 2. Station Schematic / Radar
        RECT mapBox{area.left, artBox.bottom + 12, area.right, artBox.bottom + 178};
        drawRoundCard(dc, mapBox, RGB(15, 22, 34), RGB(31, 43, 62), 12, 1);
        renderStationSchematic(dc, mapBox);

        // 3. Player Telemetry HUD
        RECT hudBox{area.left, mapBox.bottom + 12, area.right, area.bottom};
        drawRoundCard(dc, hudBox, RGB(15, 22, 34), RGB(31, 43, 62), 12, 1);
        renderPlayerHud(dc, hudBox);
    }

    void renderSceneViewport(HDC dc, const RECT& box) {
        HRGN clip = CreateRoundRectRgn(box.left + 1, box.top + 1, box.right - 1, box.bottom - 1, 10, 10);
        SelectClipRgn(dc, clip);

        const int w = box.right - box.left;
        const int h = box.bottom - box.top;
        const SceneId sid = world_.currentSceneId();
        const Player& p = world_.player();
        const double t = static_cast<double>(animTick_) * 0.08;

        // Starfield
        for (int i = 0; i < 42; ++i) {
            int sx = box.left + ((i * 73 + 19) % (w - 16)) + 8;
            int sy = box.top + ((i * 47 + 31) % (h - 16)) + 8;
            int bright = 110 + static_cast<int>(60.0 * std::sin(t + i * 0.7));
            COLORREF starCol = (i % 5 == 0) ? RGB(bright, bright + 25, 255)
                                            : RGB(bright, bright, bright + 15);
            SetPixel(dc, sx, sy, starCol);
            if (i % 7 == 0) {
                SetPixel(dc, sx + 1, sy, starCol);
                SetPixel(dc, sx, sy + 1, starCol);
            }
        }

        // Theta-4 Magnetar in upper-left sky
        const int mx = box.left + 64;
        const int my = box.top + 56;
        {
            HPEN ringPen = CreatePen(PS_SOLID, 1, RGB(88, 28, 135));
            HGDIOBJ oldPen = SelectObject(dc, ringPen);
            HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Arc(dc, mx - 46, my - 14, mx + 46, my + 14, mx + 46, my, mx - 46, my);
            SelectObject(dc, oldPen);
            DeleteObject(ringPen);

            HBRUSH magBr = CreateSolidBrush(RGB(147, 51, 234));
            HPEN magPen = CreatePen(PS_SOLID, 2, RGB(216, 180, 254));
            SelectObject(dc, magBr);
            SelectObject(dc, magPen);
            Ellipse(dc, mx - 18, my - 18, mx + 18, my + 18);
            SelectObject(dc, oldBr);
            SelectObject(dc, oldPen);
            DeleteObject(magBr);
            DeleteObject(magPen);
        }

        const int cx = box.left + w / 2 + 20;
        const int cy = box.top + h / 2 + 12;

        // Scene-specific vector illustration
        if (sid == SceneId::Title_Select || sid == SceneId::Ending_SecretTrue) {
            // Rotating Station Erebus-9 ring + Harmonic lighthouse waves
            for (int r = 1; r <= 3; ++r) {
                int rad = 28 + r * 22 + static_cast<int>(6.0 * std::sin(t * 1.4 - r));
                COLORREF waveCol = (sid == SceneId::Ending_SecretTrue)
                                       ? RGB(45, 212, 191)
                                       : RGB(56, 189, 248);
                HPEN pen = CreatePen(PS_DOT, 1, waveCol);
                HGDIOBJ op = SelectObject(dc, pen);
                HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Ellipse(dc, cx - rad, cy - rad, cx + rad, cy + rad);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(pen);
            }
            // Station core ring
            HPEN stPen = CreatePen(PS_SOLID, 3, RGB(148, 163, 184));
            HGDIOBJ op = SelectObject(dc, stPen);
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Ellipse(dc, cx - 42, cy - 22, cx + 42, cy + 22);
            MoveToEx(dc, cx, cy - 48, nullptr);
            LineTo(dc, cx, cy + 48);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(stPen);

            // Core beacon
            COLORREF coreCol = (sid == SceneId::Ending_SecretTrue)
                                   ? RGB(251, 191, 36)
                                   : RGB(192, 132, 252);
            HBRUSH cb = CreateSolidBrush(coreCol);
            HPEN cp = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
            op = SelectObject(dc, cp);
            ob = SelectObject(dc, cb);
            Ellipse(dc, cx - 8, cy - 8, cx + 8, cy + 8);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(cb);
            DeleteObject(cp);
        } else if (sid == SceneId::Act1_Airlock || sid == SceneId::Act1_Bulkhead) {
            // Airlock / Bulkhead structural frame
            HPEN framePen = CreatePen(PS_SOLID, 3, RGB(71, 85, 105));
            HGDIOBJ op = SelectObject(dc, framePen);
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, cx - 85, cy - 60, cx + 85, cy + 65);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(framePen);

            if (sid == SceneId::Act1_Bulkhead && p.hasFlag("sealed_bulkhead")) {
                fillRectSolid(dc, RECT{cx - 82, cy - 57, cx + 82, cy + 62}, RGB(30, 41, 59));
                drawTextBox(dc, fontSmall_, "QUARANTINE SEALED",
                            RECT{cx - 80, cy - 10, cx + 80, cy + 16}, RGB(56, 189, 248),
                            DT_CENTER | DT_SINGLELINE);
            } else {
                // Drifting violet spore particles
                for (int i = 0; i < 14; ++i) {
                    int px = cx - 70 + ((i * 23 + static_cast<int>(t * 14)) % 140);
                    int py = cy - 45 + ((i * 19 + static_cast<int>(std::sin(t + i) * 12) + 90) % 95);
                    HBRUSH sb = CreateSolidBrush(RGB(192, 132, 252));
                    HPEN sp = CreatePen(PS_SOLID, 1, RGB(233, 213, 255));
                    HGDIOBJ o1 = SelectObject(dc, sp);
                    HGDIOBJ o2 = SelectObject(dc, sb);
                    Ellipse(dc, px - 3, py - 3, px + 3, py + 3);
                    SelectObject(dc, o2);
                    SelectObject(dc, o1);
                    DeleteObject(sb);
                    DeleteObject(sp);
                }
            }
            // Warning pulse beacon
            COLORREF beacon = (animTick_ % 16 < 8) ? RGB(239, 68, 68) : RGB(127, 29, 29);
            HBRUSH bb = CreateSolidBrush(beacon);
            HPEN bp = CreatePen(PS_SOLID, 1, beacon);
            op = SelectObject(dc, bp);
            ob = SelectObject(dc, bb);
            Ellipse(dc, cx - 6, cy - 72, cx + 6, cy - 60);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(bb);
            DeleteObject(bp);
        } else if (sid == SceneId::Act2_MedBay || sid == SceneId::Act2_ServerVault) {
            if (sid == SceneId::Act2_MedBay) {
                // Cryo-Med ECG Wave & 3 Cryo Pods
                for (int i = -1; i <= 1; ++i) {
                    RECT pod{cx + i * 56 - 20, cy - 52, cx + i * 56 + 20, cy + 18};
                    drawRoundCard(dc, pod, RGB(15, 32, 52), RGB(56, 189, 248), 12, 1);
                }
                HPEN ecg = CreatePen(PS_SOLID, 2,
                                     p.hasFlag("sealed_bulkhead") ? RGB(34, 197, 94)
                                                                  : RGB(192, 132, 252));
                HGDIOBJ op = SelectObject(dc, ecg);
                int baseY = cy + 50;
                MoveToEx(dc, cx - 95, baseY, nullptr);
                for (int x = -95; x <= 95; x += 6) {
                    int phase = (x + animTick_ * 6 + 300) % 72;
                    int dy = 0;
                    if (phase > 24 && phase < 32) dy = -22;
                    else if (phase >= 32 && phase < 38) dy = 14;
                    else if (phase >= 38 && phase < 46) dy = -8;
                    LineTo(dc, cx + x, baseY + dy);
                }
                SelectObject(dc, op);
                DeleteObject(ecg);
            } else {
                // VESPERS AI Optic Core + Hunter Drone reticle if alarm
                COLORREF eyeCol = p.hasFlag("alarm_triggered") ? RGB(239, 68, 68)
                                                               : RGB(245, 158, 11);
                for (int r = 1; r <= 3; ++r) {
                    int rad = 16 * r + static_cast<int>(3.0 * std::sin(t * 2.0 + r));
                    HPEN ep = CreatePen(PS_SOLID, 2, eyeCol);
                    HGDIOBJ op = SelectObject(dc, ep);
                    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                    Ellipse(dc, cx - rad, cy - rad, cx + rad, cy + rad);
                    SelectObject(dc, ob);
                    SelectObject(dc, op);
                    DeleteObject(ep);
                }
                HBRUSH eb = CreateSolidBrush(eyeCol);
                HPEN ep = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
                HGDIOBJ op = SelectObject(dc, ep);
                HGDIOBJ ob = SelectObject(dc, eb);
                Ellipse(dc, cx - 8, cy - 8, cx + 8, cy + 8);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(eb);
                DeleteObject(ep);
            }
        } else if (sid == SceneId::Act3_Approach || sid == SceneId::Act3_NeuralCore) {
            // The Lazarus Lattice Amethyst Spire + Neural Filaments
            for (int i = 0; i < 8; ++i) {
                double ang = t * 0.4 + i * (3.1415926 / 4.0);
                int nx = cx + static_cast<int>(std::cos(ang) * 76.0);
                int ny = cy + static_cast<int>(std::sin(ang) * 52.0);
                HPEN fp = CreatePen(PS_SOLID, 1, RGB(251, 191, 36));
                HGDIOBJ op = SelectObject(dc, fp);
                MoveToEx(dc, cx, cy, nullptr);
                LineTo(dc, nx, ny);
                SelectObject(dc, op);
                DeleteObject(fp);

                HBRUSH nb = CreateSolidBrush(RGB(56, 189, 248));
                HPEN np = CreatePen(PS_SOLID, 1, RGB(186, 230, 253));
                op = SelectObject(dc, np);
                HGDIOBJ ob = SelectObject(dc, nb);
                Ellipse(dc, nx - 5, ny - 5, nx + 5, ny + 5);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(nb);
                DeleteObject(np);
            }
            POINT spire[4] = {
                {cx, cy - 48},
                {cx + 22, cy},
                {cx, cy + 48},
                {cx - 22, cy}
            };
            HBRUSH sb = CreateSolidBrush(RGB(168, 85, 247));
            HPEN sp = CreatePen(PS_SOLID, 2, RGB(233, 213, 255));
            HGDIOBJ op = SelectObject(dc, sp);
            HGDIOBJ ob = SelectObject(dc, sb);
            Polygon(dc, spire, 4);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(sb);
            DeleteObject(sp);
        } else {
            // Act IV / Heroic / Compromise / Doom — Kestrel Ship Silhouette
            int shift = (sid == SceneId::Ending_Heroic)
                            ? static_cast<int>((animTick_ % 40) * 2) - 20
                            : 0;
            int sx = cx + shift;
            int sy = cy;

            if (sid == SceneId::Ending_Doom) {
                // Creeping violet crystal shards
                for (int i = 0; i < 6; ++i) {
                    int x0 = box.left + 40 + i * 52;
                    POINT shard[3] = {{x0, box.bottom - 18},
                                      {x0 + 18, cy - 10 + (i % 3) * 14},
                                      {x0 + 34, box.bottom - 18}};
                    HBRUSH db = CreateSolidBrush(RGB(126, 34, 206));
                    HPEN dp = CreatePen(PS_SOLID, 1, RGB(216, 180, 254));
                    HGDIOBJ op = SelectObject(dc, dp);
                    HGDIOBJ ob = SelectObject(dc, db);
                    Polygon(dc, shard, 3);
                    SelectObject(dc, ob);
                    SelectObject(dc, op);
                    DeleteObject(db);
                    DeleteObject(dp);
                }
            } else {
                // Thruster flame
                COLORREF thrust = (sid == SceneId::Ending_Compromise) ? RGB(245, 158, 11)
                                                                      : RGB(56, 189, 248);
                HPEN tp = CreatePen(PS_SOLID, 4, thrust);
                HGDIOBJ op = SelectObject(dc, tp);
                MoveToEx(dc, sx - 36, sy - 6, nullptr);
                LineTo(dc, sx - 64 - (animTick_ % 10), sy - 6);
                MoveToEx(dc, sx - 36, sy + 6, nullptr);
                LineTo(dc, sx - 64 - (animTick_ % 10), sy + 6);
                SelectObject(dc, op);
                DeleteObject(tp);

                // Kestrel Hull
                POINT hull[5] = {
                    {sx + 46, sy},
                    {sx - 12, sy - 22},
                    {sx - 38, sy - 14},
                    {sx - 38, sy + 14},
                    {sx - 12, sy + 22}
                };
                HBRUSH hb = CreateSolidBrush(RGB(51, 65, 85));
                HPEN hp = CreatePen(PS_SOLID, 2, RGB(226, 232, 240));
                op = SelectObject(dc, hp);
                HGDIOBJ ob = SelectObject(dc, hb);
                Polygon(dc, hull, 5);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(hb);
                DeleteObject(hp);
            }
        }

        // Viewport Caption Overlay
        drawTextBox(dc, fontSmall_, "SENSOR FEED // THETA-4 ORBIT",
                    RECT{box.left + 12, box.bottom - 24, box.right - 12, box.bottom - 6},
                    RGB(100, 116, 139), DT_LEFT | DT_SINGLELINE);

        SelectClipRgn(dc, nullptr);
        DeleteObject(clip);
    }

    void renderStationSchematic(HDC dc, const RECT& box) {
        drawTextBox(dc, fontSmall_, "STATION SCHEMATIC & FLAGS",
                    RECT{box.left + 14, box.top + 10, box.right - 14, box.top + 28},
                    RGB(148, 163, 184), DT_LEFT | DT_SINGLELINE);

        struct Node {
            SceneId id;
            const char* label;
        };
        const Node nodes[] = {
            {SceneId::Act1_Airlock, "AIRLOCK"},
            {SceneId::Act1_Bulkhead, "SPINE B"},
            {SceneId::Act2_MedBay, "MED-BAY"},
            {SceneId::Act2_ServerVault, "VAULT"},
            {SceneId::Act3_Approach, "REACTOR"},
            {SceneId::Act3_NeuralCore, "CORE"},
            {SceneId::Act4_Evacuation, "GANTRY"}
        };

        const int count = 7;
        const int startX = box.left + 28;
        const int span = (box.right - box.left) - 56;
        const int y = box.top + 56;
        const SceneId cur = world_.currentSceneId();

        int activeIdx = -1;
        for (int i = 0; i < count; ++i) {
            if (nodes[i].id == cur) activeIdx = i;
        }
        if (cur == SceneId::Ending_Heroic || cur == SceneId::Ending_Compromise ||
            cur == SceneId::Ending_Doom || cur == SceneId::Ending_SecretTrue) {
            activeIdx = 6;
        }

        HPEN linePen = CreatePen(PS_SOLID, 2, RGB(51, 65, 85));
        HGDIOBJ op = SelectObject(dc, linePen);
        MoveToEx(dc, startX, y, nullptr);
        LineTo(dc, startX + span, y);
        SelectObject(dc, op);
        DeleteObject(linePen);

        for (int i = 0; i < count; ++i) {
            int nx = startX + (span * i) / (count - 1);
            COLORREF fill = RGB(30, 41, 59);
            COLORREF border = RGB(71, 85, 105);
            if (i < activeIdx) {
                fill = RGB(14, 116, 144);
                border = RGB(56, 189, 248);
            } else if (i == activeIdx) {
                fill = RGB(56, 189, 248);
                border = RGB(224, 242, 254);
            }

            HBRUSH nb = CreateSolidBrush(fill);
            HPEN np = CreatePen(PS_SOLID, 2, border);
            HGDIOBJ o1 = SelectObject(dc, np);
            HGDIOBJ o2 = SelectObject(dc, nb);
            Ellipse(dc, nx - 8, y - 8, nx + 8, y + 8);
            SelectObject(dc, o2);
            SelectObject(dc, o1);
            DeleteObject(nb);
            DeleteObject(np);

            drawTextBox(dc, fontSmall_, nodes[i].label,
                        RECT{nx - 26, y + 12, nx + 26, y + 28},
                        (i == activeIdx) ? RGB(224, 242, 254) : RGB(100, 116, 139),
                        DT_CENTER | DT_SINGLELINE);
        }

        // Consequence status badges
        const Player& p = world_.player();
        const int badgeY = box.top + 96;
        const int bw = ((box.right - box.left) - 40) / 3;

        auto drawFlagPill = [&](int idx, const std::string& title, const std::string& val,
                                COLORREF valCol) {
            RECT r{box.left + 14 + idx * (bw + 6), badgeY,
                   box.left + 14 + idx * (bw + 6) + bw, badgeY + 52};
            drawRoundCard(dc, r, RGB(20, 29, 45), RGB(38, 53, 77), 8, 1);
            drawTextBox(dc, fontSmall_, title, RECT{r.left + 6, r.top + 6, r.right - 6, r.top + 22},
                        RGB(148, 163, 184), DT_CENTER | DT_SINGLELINE);
            drawTextBox(dc, fontSmall_, val, RECT{r.left + 6, r.top + 26, r.right - 6, r.top + 46},
                        valCol, DT_CENTER | DT_SINGLELINE);
        };

        if (cur == SceneId::Title_Select) {
            drawFlagPill(0, "THORNE", "UNKNOWN", RGB(148, 163, 184));
            drawFlagPill(1, "BULKHEAD", "UNKNOWN", RGB(148, 163, 184));
            drawFlagPill(2, "SECURITY", "UNKNOWN", RGB(148, 163, 184));
        } else {
            drawFlagPill(0, "THORNE",
                         p.hasFlag("saved_thorne") ? "RESCUED" : "MIA",
                         p.hasFlag("saved_thorne") ? RGB(52, 211, 153) : RGB(248, 113, 113));
            drawFlagPill(1, "BULKHEAD",
                         p.hasFlag("sealed_bulkhead") ? "SEALED" : "OPEN",
                         p.hasFlag("sealed_bulkhead") ? RGB(56, 189, 248) : RGB(251, 191, 36));
            drawFlagPill(2, "SECURITY",
                         p.hasFlag("alarm_triggered") ? "ALERT!" : "SILENT",
                         p.hasFlag("alarm_triggered") ? RGB(248, 113, 113) : RGB(52, 211, 153));
        }
    }

    void renderPlayerHud(HDC dc, const RECT& box) {
        const Player& p = world_.player();
        const bool isTitle = (world_.currentSceneId() == SceneId::Title_Select);

        std::string header = isTitle ? "SPECIALIST TELEMETRY (READY)"
                                     : (p.name + "  -  " + p.archetypeName());
        drawTextBox(dc, fontSmall_, header,
                    RECT{box.left + 14, box.top + 10, box.right - 14, box.top + 28},
                    RGB(226, 232, 240), DT_LEFT | DT_SINGLELINE);

        auto drawBar = [&](int topY, const std::string& name, int cur, int maxV, COLORREF fillCol) {
            std::ostringstream oss;
            oss << name << "  " << cur << "/" << maxV;
            drawTextBox(dc, fontMono_, oss.str(),
                        RECT{box.left + 14, topY, box.left + 165, topY + 18},
                        RGB(203, 213, 225), DT_LEFT | DT_SINGLELINE);

            RECT track{box.left + 170, topY + 2, box.right - 16, topY + 16};
            drawRoundCard(dc, track, RGB(23, 32, 48), RGB(51, 65, 85), 6, 1);

            if (maxV > 0 && cur > 0) {
                int fillW = ((track.right - track.left - 4) * cur) / maxV;
                RECT fillR{track.left + 2, track.top + 2,
                           track.left + 2 + std::max(6, fillW), track.bottom - 2};
                fillRectSolid(dc, fillR, fillCol);
            }
        };

        if (isTitle) {
            drawTextBox(dc, fontBody_,
                        "Select an archetype on the right to initialize vital telemetry and gear.",
                        RECT{box.left + 14, box.top + 42, box.right - 14, box.bottom - 12},
                        RGB(148, 163, 184), DT_LEFT | DT_WORDBREAK);
            return;
        }

        COLORREF hpCol = (p.hp * 100 / std::max(1, p.maxHp) > 50)
                             ? RGB(34, 197, 94)
                             : ((p.hp * 100 / std::max(1, p.maxHp) > 25) ? RGB(245, 158, 11)
                                                                       : RGB(239, 68, 68));
        drawBar(box.top + 36, "HEALTH", p.hp, p.maxHp, hpCol);
        drawBar(box.top + 62, "ENERGY", p.energy, p.maxEnergy, RGB(56, 189, 248));

        std::ostringstream techOss;
        techOss << "TECH / INTELLECT: " << p.techIntellect;
        drawTextBox(dc, fontMono_, techOss.str(),
                    RECT{box.left + 14, box.top + 90, box.right - 14, box.top + 108},
                    RGB(192, 132, 252), DT_LEFT | DT_SINGLELINE);

        drawTextBox(dc, fontSmall_, "INVENTORY:",
                    RECT{box.left + 14, box.top + 114, box.right - 14, box.top + 132},
                    RGB(148, 163, 184), DT_LEFT | DT_SINGLELINE);

        // Render inventory pills neatly
        int px = box.left + 14;
        int py = box.top + 136;
        for (const auto& item : p.inventory) {
            int itemW = static_cast<int>(item.size()) * 7 + 20;
            if (px + itemW > box.right - 14) {
                px = box.left + 14;
                py += 26;
            }
            if (py + 22 > box.bottom - 6) break;
            RECT pill{px, py, px + itemW, py + 22};
            drawRoundCard(dc, pill, RGB(22, 36, 56), RGB(56, 189, 248), 8, 1);
            drawTextBox(dc, fontSmall_, item, pill, RGB(186, 230, 253),
                        DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            px += itemW + 6;
        }
    }

    // ------------------------------------------------------------------------
    // RIGHT PANEL: TITLE & CHARACTER SELECT
    // ------------------------------------------------------------------------
    void renderTitleRightPanel(HDC dc, const RECT& area) {
        drawRoundCard(dc, area, RGB(15, 22, 34), RGB(31, 43, 62), 12, 1);

        int y = area.top + 20;
        const int left = area.left + 24;
        const int right = area.right - 24;
        const int textW = right - left;

        drawTextBox(dc, fontTitle_, "DERELICT STATION EREBUS-9",
                    RECT{left, y, right, y + 32}, RGB(248, 250, 252), DT_LEFT | DT_SINGLELINE);
        y += 38;

        std::string intro = world_.currentScene().description(world_.player());
        int introH = measureTextHeight(dc, fontBody_, intro, textW);
        drawTextBox(dc, fontBody_, intro, RECT{left, y, right, y + introH + 4},
                    RGB(203, 213, 225), DT_LEFT | DT_WORDBREAK);
        y += introH + 22;

        // Callsign input field
        drawTextBox(dc, fontSmall_, "OPERATOR CALLSIGN (Click to edit):",
                    RECT{left, y, right, y + 20}, RGB(148, 163, 184), DT_LEFT | DT_SINGLELINE);
        y += 22;

        RECT nameBox{left, y, left + 280, y + 36};
        bool hovName = (hoveredAction_ == ACT_CALLSIGN_FOCUS);
        drawRoundCard(dc, nameBox, RGB(10, 14, 23),
                      callsignFocused_ ? RGB(56, 189, 248)
                                       : (hovName ? RGB(100, 116, 139) : RGB(51, 65, 85)),
                      8, callsignFocused_ ? 2 : 1);
        std::string displayCall = callsignInput_;
        if (callsignFocused_ && (animTick_ % 16 < 8)) {
            displayCall += "|";
        }
        drawTextBox(dc, fontBody_, displayCall,
                    RECT{nameBox.left + 12, nameBox.top + 6, nameBox.right - 12, nameBox.bottom - 6},
                    RGB(248, 250, 252), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        hitRegions_.push_back({nameBox, ACT_CALLSIGN_FOCUS});
        y += 54;

        drawTextBox(dc, fontSmall_, "SELECT SPECIALIST ARCHETYPE TO LAUNCH EXPEDITION:",
                    RECT{left, y, right, y + 20}, RGB(148, 163, 184), DT_LEFT | DT_SINGLELINE);
        y += 26;

        struct CardInfo {
            int actionId;
            const char* key;
            const char* title;
            const char* stats;
            const char* perk;
            COLORREF accent;
        };
        const CardInfo cards[3] = {
            {ACT_PICK_ENGINEER, "[1]", "SYSTEMS ENGINEER",
             "HP: 100   |   ENERGY: 100   |   TECH/INT: 9   |   GEAR: Diagnostic Multi-Tool",
             "Bypasses magnetic bulkheads silently, hijacks drones & wires Ark Buffers.",
             RGB(56, 189, 248)},
            {ACT_PICK_SECURITY, "[2]", "SECURITY OFFICER",
             "HP: 135   |   ENERGY:  90   |   TECH/INT: 5   |   GEAR: Pulse Baton",
             "Breaches reinforced doors, crushes Hunter-Drones & intimidates station AI.",
             RGB(245, 158, 11)},
            {ACT_PICK_XENO, "[3]", "XENOBIOLOGIST",
             "HP:  80   |   ENERGY: 110   |   TECH/INT: 10  |   GEAR: Bio-Scanner",
             "Analyzes alien spores, crafts Anti-Resonance Serum & decodes harmonics.",
             RGB(192, 132, 252)}
        };

        for (const auto& c : cards) {
            RECT card{left, y, right, y + 92};
            bool hov = (hoveredAction_ == c.actionId);
            drawRoundCard(dc, card, hov ? RGB(26, 38, 58) : RGB(19, 28, 44),
                          hov ? c.accent : RGB(42, 57, 82), 10, hov ? 2 : 1);

            // Left accent stripe
            fillRectSolid(dc, RECT{card.left + 1, card.top + 8, card.left + 5, card.bottom - 8},
                          c.accent);

            RECT badge{card.left + 18, card.top + 14, card.left + 50, card.top + 38};
            drawRoundCard(dc, badge, RGB(12, 18, 29), c.accent, 6, 1);
            drawTextBox(dc, fontSmall_, c.key, badge, c.accent,
                        DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            drawTextBox(dc, fontHeading_, c.title,
                        RECT{card.left + 62, card.top + 14, card.right - 16, card.top + 38},
                        RGB(248, 250, 252), DT_LEFT | DT_SINGLELINE);
            drawTextBox(dc, fontMono_, c.stats,
                        RECT{card.left + 18, card.top + 44, card.right - 16, card.top + 62},
                        c.accent, DT_LEFT | DT_SINGLELINE);
            drawTextBox(dc, fontBody_, c.perk,
                        RECT{card.left + 18, card.top + 64, card.right - 16, card.top + 86},
                        RGB(148, 163, 184), DT_LEFT | DT_SINGLELINE);

            hitRegions_.push_back({card, c.actionId});
            y += 104;
        }
    }

    // ------------------------------------------------------------------------
    // RIGHT PANEL: ACTIVE SCENE NARRATIVE & CHOICE CARDS
    // ------------------------------------------------------------------------
    void renderPlayRightPanel(HDC dc, const RECT& area) {
        drawRoundCard(dc, area, RGB(15, 22, 34), RGB(31, 43, 62), 12, 1);

        const Scene& scene = world_.currentScene();
        const Player& p = world_.player();
        const int left = area.left + 24;
        const int right = area.right - 24;
        const int textW = right - left;
        int y = area.top + 18;

        // Act & Location Header
        COLORREF actCol = scene.isEnding() ? RGB(251, 191, 36) : RGB(56, 189, 248);
        if (scene.id() == SceneId::Ending_Doom) actCol = RGB(239, 68, 68);
        else if (scene.id() == SceneId::Ending_Heroic) actCol = RGB(34, 197, 94);
        else if (scene.id() == SceneId::Ending_SecretTrue) actCol = RGB(56, 232, 200);

        drawTextBox(dc, fontSmall_, scene.actHeader(),
                    RECT{left, y, right, y + 18}, actCol, DT_LEFT | DT_SINGLELINE);
        y += 20;
        drawTextBox(dc, fontTitle_, scene.locationTitle(),
                    RECT{left, y, right, y + 32}, RGB(248, 250, 252), DT_LEFT | DT_SINGLELINE);
        y += 38;

        // Divider
        fillRectSolid(dc, RECT{left, y, right, y + 1}, RGB(38, 53, 77));
        y += 12;

        // Pending Event / Consequence Log Banner
        const auto& events = world_.pendingEvents();
        if (!events.empty()) {
            std::ostringstream evOss;
            for (std::size_t i = 0; i < events.size(); ++i) {
                if (i > 0) evOss << "\n";
                evOss << ">> " << events[i];
            }
            std::string evText = evOss.str();
            int evH = measureTextHeight(dc, fontSmall_, evText, textW - 24);
            RECT evBox{left, y, right, y + evH + 16};
            drawRoundCard(dc, evBox, RGB(20, 32, 48), RGB(56, 189, 248), 8, 1);
            drawTextBox(dc, fontSmall_, evText,
                        RECT{evBox.left + 12, evBox.top + 8, evBox.right - 12, evBox.bottom - 8},
                        RGB(186, 230, 253), DT_LEFT | DT_WORDBREAK);
            y = evBox.bottom + 14;
        }

        // Narrative Scene Description
        std::string desc = scene.description(p);
        int descH = measureTextHeight(dc, fontBody_, desc, textW);
        drawTextBox(dc, fontBody_, desc, RECT{left, y, right, y + descH + 4},
                    RGB(226, 232, 240), DT_LEFT | DT_WORDBREAK);
        y += descH + 18;

        // Choices Header
        drawTextBox(dc, fontSmall_,
                    scene.isEnding() ? "EXPEDITION COMPLETE" : "CHOOSE YOUR ACTION (Click or Press 1-6):",
                    RECT{left, y, right, y + 20}, RGB(148, 163, 184), DT_LEFT | DT_SINGLELINE);
        y += 24;

        // Choice Cards
        const auto& choices = world_.activeChoices();
        const int availBottom = area.bottom - 16;
        const int remainingH = std::max(60, availBottom - y);
        const int count = static_cast<int>(choices.size());
        const int gap = 8;
        const int maxCardH = (count > 0) ? std::min(68, (remainingH - gap * (count - 1)) / count) : 56;

        for (int i = 0; i < count; ++i) {
            const Choice& c = choices[static_cast<std::size_t>(i)];
            const int actId = ACT_CHOICE_BASE + i;
            bool hov = (hoveredAction_ == actId);

            int cardH = std::max(44, maxCardH);
            RECT card{left, y, right, y + cardH};

            drawRoundCard(dc, card, hov ? RGB(26, 39, 60) : RGB(19, 28, 44),
                          hov ? c.accentColor : RGB(42, 57, 82), 9, hov ? 2 : 1);

            fillRectSolid(dc, RECT{card.left + 1, card.top + 6, card.left + 5, card.bottom - 6},
                          c.accentColor);

            std::ostringstream keyOss;
            keyOss << "[" << (i + 1) << "]";
            RECT keyBox{card.left + 14, card.top + (cardH - 26) / 2, card.left + 44,
                        card.top + (cardH - 26) / 2 + 26};
            drawRoundCard(dc, keyBox, RGB(12, 18, 29), c.accentColor, 6, 1);
            drawTextBox(dc, fontSmall_, keyOss.str(), keyBox, c.accentColor,
                        DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            // Tag + Label
            int textLeft = card.left + 56;
            if (!c.tag.empty() && cardH >= 52) {
                drawTextBox(dc, fontSmall_, c.tag,
                            RECT{textLeft, card.top + 6, card.right - 12, card.top + 22},
                            c.accentColor, DT_LEFT | DT_SINGLELINE);
                drawTextBox(dc, fontBody_, c.label,
                            RECT{textLeft, card.top + 23, card.right - 12, card.bottom - 6},
                            RGB(241, 245, 249), DT_LEFT | DT_WORDBREAK);
            } else {
                std::string combined = c.tag.empty() ? c.label : ("[" + c.tag + "] " + c.label);
                drawTextBox(dc, fontBody_, combined,
                            RECT{textLeft, card.top + 6, card.right - 12, card.bottom - 6},
                            RGB(241, 245, 249), DT_LEFT | DT_WORDBREAK);
            }

            hitRegions_.push_back({card, actId});
            y += cardH + gap;
        }
    }
};

} // namespace erebus

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    erebus::GuiWindow window;
    if (!window.create(hInstance)) {
        MessageBoxA(nullptr, "Failed to initialize Erebus-9 window.", "Error", MB_ICONERROR);
        return 1;
    }
    return window.messageLoop();
}
