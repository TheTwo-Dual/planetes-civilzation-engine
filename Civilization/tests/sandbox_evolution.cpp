// W-stage micro-sandbox: a deliberately independent implementation of the
// civilization-evolution model. It does not include any simulator header.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sandbox {

constexpr int kGridWidth = 10;
constexpr int kGridHeight = 10;
constexpr int kAgentCount = 50;
constexpr int kDefaultTicks = 200;
constexpr double kThetaMeta = 1.0;
constexpr double kNeedPerTick = 0.35;
constexpr double kContactRadius = 1.0;
constexpr double kHighAffinity = 5.0;
constexpr double kSharingChance = 0.12;
constexpr int kCrowdLimit = 3;
constexpr double kCrowdPressure = 2.0;
constexpr int kMaxAgents = 120;
constexpr int kMaxAge = 100;
constexpr double kBirthFoodThreshold = 4.0;
constexpr double kBirthChance = 0.25;
constexpr double kInnovationFoodCost = 0.2;

double clamp01(double value) {
    if (value < 0.0) return 0.0;
    if (value > 1.0) return 1.0;
    return value;
}

struct Cell {
    double food = 0.0;
    double yield = 0.0;
    double food_capacity = 5.0;
};

struct Agent {
    int id = 0;
    int x = 0;
    int y = 0;
    double food = 1.0;
    double inertia = 0.0;
    double sat_survival = 1.0;
    double sat_security = 1.0;
    double pref_survival = 1.0;
    double pref_raid = 1.0;
    double pref_cooperate = 0.5;
    bool alive = true;
    int age = 0;
    int max_age = kMaxAge;
    int starve_ticks = 0;
    int last_action_tick = -100;
    int stay_ticks = 0;
    bool high_inertia_logged = false;
    bool newborn = false;
    bool innovated = false;
    std::unordered_map<int, double> contact_freq;

    double get_distance(int other_id) const {
        auto it = contact_freq.find(other_id);
        const double frequency = it == contact_freq.end() ? 0.0 : it->second;
        return 1.0 / (frequency + 0.5);
    }
};

class SpatialGrid {
public:
    void initialize(std::mt19937& rng) {
        std::uniform_real_distribution<double> noise(-0.03, 0.03);
        std::uniform_real_distribution<double> initial(0.5, 2.0);
        for (int y = 0; y < kGridHeight; ++y) {
            for (int x = 0; x < kGridWidth; ++x) {
                const double dx = x - 7.0;
                const double dy = y - 7.0;
                const double fertile = std::exp(-(dx * dx + dy * dy) / 8.0);
                cells_[y][x].yield = std::max(0.05, 0.55 + 0.35 * fertile + noise(rng));
                cells_[y][x].food = 1.0 + 1.5 * fertile + initial(rng) * 0.25;
            }
        }
    }

    void regenerate() {
        for (int y = 0; y < kGridHeight; ++y) {
            for (int x = 0; x < kGridWidth; ++x) {
                cells_[y][x].food = std::min(cells_[y][x].food_capacity, cells_[y][x].food + cells_[y][x].yield);
            }
        }
    }

    Cell& at(int x, int y) { return cells_[y][x]; }
    const Cell& at(int x, int y) const { return cells_[y][x]; }

    int crowd(int x, int y, const std::vector<Agent>& agents) const {
        int count = 0;
        for (const Agent& agent : agents) {
            if (!agent.alive) continue;
            if (agent.x == x && agent.y == y) ++count;
        }
        return count;
    }

    double total_food() const {
        double total = 0.0;
        for (int y = 0; y < kGridHeight; ++y) {
            for (int x = 0; x < kGridWidth; ++x) total += cells_[y][x].food;
        }
        return total;
    }

private:
    Cell cells_[kGridHeight][kGridWidth];
};

struct Culture {
    int hold = 0;
    int migrate = 0;
    int raid = 0;
    int share = 0;

    int total() const { return hold + migrate + raid + share; }
    void reset() { hold = migrate = raid = share = 0; }
};

class Sandbox {
public:
    Sandbox(int seed, int ticks) : rng_(static_cast<std::uint32_t>(seed)), ticks_(ticks) {
        grid_.initialize(rng_);
        seed_agents();
    }

    void run() {
        std::cout << "=== Evolution micro-sandbox ===\n";
        std::cout << "grid=" << kGridWidth << "x" << kGridHeight
                  << " agents=" << kAgentCount << " ticks=" << ticks_
                  << " theta_meta=" << kThetaMeta << "\n\n";

        for (int tick = 1; tick <= ticks_; ++tick) {
            current_tick_ = tick;
            grid_.regenerate();
            update_contacts();
            log_alliances();
            process_sharing();

            const size_t agent_count = agents_.size();
            for (size_t i = 0; i < agent_count; ++i) {
                if (!agents_[i].alive) continue;
                if (agents_[i].newborn) {
                    agents_[i].newborn = false;
                    continue;
                }
                ++agents_[i].age;
                if (agents_[i].age >= agents_[i].max_age) {
                    die_agent(i, true);
                    continue;
                }
                update_inertia(agents_[i]);
                const int old_id = agents_[i].id;
                forage_and_eat(i);
                if (!agents_[i].alive || agents_[i].id != old_id) continue;
                maybe_metabolize(i);
                if (!agents_[i].alive || agents_[i].id != old_id) continue;
                maybe_reproduce(i);
            }

            if (tick % 100 == 0) {
                settle_culture(tick);
            }
            if (tick == 100) {
                maybe_log_famine(tick);
            }
        }

        print_summary();
    }

private:
    std::mt19937 rng_;
    int ticks_ = kDefaultTicks;
    int current_tick_ = 0;
    SpatialGrid grid_;
    std::vector<Agent> agents_;
    Culture culture_;
    std::set<std::pair<int, int>> logged_alliances_;
    int alliance_logs_ = 0;
    int total_migrations_ = 0;
    int total_raids_ = 0;
    int total_holds_ = 0;
    int total_shares_ = 0;
    int dependency_logs_ = 0;
    int high_inertia_logs_ = 0;
    int crowd_riots_ = 0;
    int total_births_ = 0;
    int birth_logs_ = 0;
    int culture_birth_logs_ = 0;
    int total_natural_deaths_ = 0;
    int total_starvation_deaths_ = 0;
    int period_natural_deaths_ = 0;
    int period_starvation_deaths_ = 0;
    int total_innovations_ = 0;
    int period_innovations_ = 0;
    int next_agent_id_ = kAgentCount;
    int deaths_ = 0;
    double culture_agri_ = 0.0;
    double culture_martial_ = 0.0;
    double culture_mobile_ = 0.0;
    double culture_share_ = 0.0;
    std::set<std::pair<int, int>> logged_dependencies_;
    std::set<std::pair<int, int>> logged_riot_regions_;

    void seed_agents() {
        std::uniform_real_distribution<double> normal_food(1.5, 3.0);
        std::uniform_real_distribution<double> rich_food(6.0, 8.0);
        std::uniform_real_distribution<double> poor_food(0.3, 0.8);
        std::uniform_real_distribution<double> sat(0.70, 0.95);
        std::uniform_real_distribution<double> pref(1.0, 1.4);
        std::uniform_real_distribution<double> pref_raid(0.8, 1.2);
        std::uniform_real_distribution<double> pref_cooperate(0.5, 1.0);

        const int centers[5][2] = {{2, 2}, {2, 7}, {5, 5}, {7, 2}, {7, 7}};
        const int offsets[6][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, -1}};
        for (int i = 0; i < kAgentCount; ++i) {
            Agent agent;
            agent.id = i;
            const int center = i % 5;
            const int slot = i % 10;
            int ox = 0;
            int oy = 0;
            if (slot >= 4) {
                ox = offsets[slot - 4][0];
                oy = offsets[slot - 4][1];
            }
            agent.x = std::max(0, std::min(kGridWidth - 1, centers[center][0] + ox));
            agent.y = std::max(0, std::min(kGridHeight - 1, centers[center][1] + oy));
            if (slot == 0) {
                agent.food = rich_food(rng_);
            } else if (slot == 5) {
                agent.food = poor_food(rng_);
            } else {
                agent.food = normal_food(rng_);
            }
            agent.inertia = 1.0 + agent.food;
            agent.sat_survival = sat(rng_);
            agent.sat_security = sat(rng_);
            agent.pref_survival = pref(rng_);
            agent.pref_raid = pref_raid(rng_);
            agent.pref_cooperate = pref_cooperate(rng_);
            if (i >= kAgentCount - 5) {
                const int sage_positions[5][2] = {{0, 0}, {9, 0}, {0, 9}, {9, 9}, {0, 5}};
                const int sage = i - (kAgentCount - 5);
                agent.x = sage_positions[sage][0];
                agent.y = sage_positions[sage][1];
                agent.food = 0.5;
                agent.sat_survival = 0.0;
                agent.inertia = 10.2;
                agent.pref_survival = 1.2;
            }
            agents_.push_back(agent);
        }
    }

    bool adjacent(const Agent& a, const Agent& b) const {
        return std::abs(a.x - b.x) <= kContactRadius && std::abs(a.y - b.y) <= kContactRadius;
    }

    void update_contacts() {
        for (size_t i = 0; i < agents_.size(); ++i) {
            if (!agents_[i].alive) continue;
            for (size_t j = i + 1; j < agents_.size(); ++j) {
                if (!agents_[j].alive) continue;
                if (!adjacent(agents_[i], agents_[j])) continue;
                agents_[i].contact_freq[agents_[j].id] += 1.0;
                agents_[j].contact_freq[agents_[i].id] += 1.0;
            }
        }
    }

    void log_alliances() {
        if (alliance_logs_ >= 12) return;
        for (size_t i = 0; i < agents_.size() && alliance_logs_ < 12; ++i) {
            if (!agents_[i].alive) continue;
            for (size_t j = i + 1; j < agents_.size() && alliance_logs_ < 12; ++j) {
                if (!agents_[j].alive) continue;
                auto it = agents_[i].contact_freq.find(agents_[j].id);
                if (it == agents_[i].contact_freq.end() || it->second < 25.0) continue;
                const std::pair<int, int> key(agents_[i].id, agents_[j].id);
                if (!logged_alliances_.insert(key).second) continue;
                std::cout << "[Tick " << current_tick_ << "] Agent " << agents_[i].id
                          << " 与 Agent " << agents_[j].id << " 接触频繁(距离"
                          << std::fixed << std::setprecision(2)
                          << agents_[i].get_distance(agents_[j].id) << ")，结成同盟。\n";
                ++alliance_logs_;
            }
        }
    }

    int high_affinity_neighbors(const Agent& agent) const {
        int count = 0;
        for (const Agent& other : agents_) {
            if (!other.alive || other.id == agent.id) continue;
            if (!adjacent(agent, other)) continue;
            auto it = agent.contact_freq.find(other.id);
            if (it != agent.contact_freq.end() && it->second >= kHighAffinity) ++count;
        }
        return count;
    }

    void update_inertia(Agent& agent) {
        ++agent.stay_ticks;
        if (agent.stay_ticks >= 10 && agent.stay_ticks % 10 == 0) {
            agent.inertia += 0.5;
        }
        agent.inertia += 0.2 * high_affinity_neighbors(agent);
        agent.inertia = std::min(12.0, agent.inertia);
        if (agent.stay_ticks >= 10 && agent.inertia > 5.0 && !agent.high_inertia_logged) {
            std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id
                      << " 因长期停留，惯性极高（I>5），拒绝迁徙。\n";
            agent.high_inertia_logged = true;
            ++high_inertia_logs_;
        }
    }

    void process_sharing() {
        std::uniform_real_distribution<double> chance(0.0, 1.0);
        for (size_t i = 0; i < agents_.size(); ++i) {
            if (!agents_[i].alive) continue;
            for (size_t j = i + 1; j < agents_.size(); ++j) {
                if (!agents_[j].alive) continue;
                Agent* donor = nullptr;
                Agent* recipient = nullptr;
                if (agents_[i].food > 5.0 && agents_[j].food < 1.0 &&
                    agents_[i].get_distance(agents_[j].id) < 0.5) {
                    donor = &agents_[i];
                    recipient = &agents_[j];
                } else if (agents_[j].food > 5.0 && agents_[i].food < 1.0 &&
                           agents_[j].get_distance(agents_[i].id) < 0.5) {
                    donor = &agents_[j];
                    recipient = &agents_[i];
                }
                if (donor == nullptr || recipient == nullptr) continue;
                if (chance(rng_) > kSharingChance * donor->pref_cooperate) continue;

                const double amount = std::min(1.0, donor->food - 5.0);
                if (amount <= 0.0) continue;
                donor->food -= amount;
                recipient->food += amount;
                recipient->contact_freq[donor->id] += 10.0;
                donor->contact_freq[recipient->id] += 1.0;
                ++culture_.share;
                ++total_shares_;

                if (dependency_logs_ < 20 &&
                    logged_dependencies_.insert(std::make_pair(recipient->id, donor->id)).second) {
                    std::cout << "[Tick " << current_tick_ << "] Agent " << recipient->id
                              << " 依附于 Agent " << donor->id << " 分享的粮食。\n";
                    ++dependency_logs_;
                }
            }
        }
    }

    Agent make_child(const Agent& parent) {
        std::uniform_real_distribution<double> mutation(-0.1, 0.1);
        Agent child;
        child.id = next_agent_id_++;
        child.x = parent.x;
        child.y = parent.y;
        child.age = 0;
        child.max_age = kMaxAge;
        child.food = 1.0;
        child.sat_survival = 0.8;
        child.sat_security = 0.7;
        child.inertia = parent.inertia * 0.5;
        child.pref_survival = std::max(0.6, std::min(1.8,
            parent.pref_survival + mutation(rng_)));
        child.pref_raid = std::max(0.4, std::min(2.0, parent.pref_raid));
        child.pref_cooperate = std::max(0.2, std::min(2.0, parent.pref_cooperate));
        if (culture_martial_ > 0.8) child.pref_raid += 0.2;
        if (culture_share_ > 0.5) child.pref_cooperate += 0.2;
        child.pref_raid = std::max(0.4, std::min(2.0, child.pref_raid));
        child.pref_cooperate = std::max(0.2, std::min(2.0, child.pref_cooperate));
        child.newborn = true;
        return child;
    }

    int find_free_slot() {
        for (size_t i = 0; i < agents_.size(); ++i) {
            if (!agents_[i].alive) return static_cast<int>(i);
        }
        if (static_cast<int>(agents_.size()) < kMaxAgents) {
            agents_.push_back(Agent());
            return static_cast<int>(agents_.size()) - 1;
        }
        return -1;
    }

    void die_agent(size_t index, bool natural) {
        Agent parent = agents_[index];
        agents_[index].alive = false;
        ++deaths_;
        if (natural) {
            ++total_natural_deaths_;
            ++period_natural_deaths_;
            if (parent.inertia > 5.0) {
                std::cout << "[Tick " << current_tick_ << "] 昔日霸主 Agent " << parent.id
                          << " 因年迈在 (" << parent.x << "," << parent.y
                          << ") 逝世，其子继承其高惯性。\n";
            } else {
                std::cout << "[Tick " << current_tick_ << "] Agent " << parent.id
                          << " 因年迈在 (" << parent.x << "," << parent.y << ") 逝世。\n";
            }
        } else {
            ++total_starvation_deaths_;
            ++period_starvation_deaths_;
            std::cout << "[Tick " << current_tick_ << "] Agent " << parent.id
                      << " 因长期缺粮死亡。\n";
        }

        const bool viable = natural || grid_.at(parent.x, parent.y).food >= 0.2;
        if (!viable) {
            std::cout << "[Tick " << current_tick_ << "] Agent " << parent.id
                      << " 的后代因饥荒未能存活。\n";
            return;
        }
        for (Agent& other : agents_) {
            if (other.alive) other.contact_freq.erase(parent.id);
        }
        agents_[index] = make_child(parent);
    }

    void maybe_reproduce(size_t index) {
        Agent parent = agents_[index];
        if (!parent.alive || parent.age < 10 || parent.food < kBirthFoodThreshold) return;
        std::uniform_real_distribution<double> chance(0.0, 1.0);
        if (chance(rng_) > kBirthChance) return;
        const int slot = find_free_slot();
        if (slot < 0) return;
        agents_[slot] = make_child(parent);
        agents_[index].food -= 2.0;
        ++total_births_;
        if (birth_logs_ < 20) {
            std::cout << "[Tick " << current_tick_ << "] Agent " << parent.id
                      << " 繁衍后代 Agent " << agents_[slot].id
                      << "（pref_raid=" << format(agents_[slot].pref_raid)
                      << "，pref_cooperate=" << format(agents_[slot].pref_cooperate)
                      << "）。\n";
            ++birth_logs_;
        }
        if (culture_martial_ > 0.8 && culture_birth_logs_ < 10) {
            std::cout << "[Tick " << current_tick_ << "] 新生代 Agent " << agents_[slot].id
                      << " 继承尚武文化（尚武 " << format(culture_martial_ * 100.0)
                      << "%），pref_raid=" << format(agents_[slot].pref_raid) << "。\n";
            ++culture_birth_logs_;
        }
    }

    void innovate(size_t index) {
        Agent& agent = agents_[index];
        agent.last_action_tick = current_tick_;
        agent.food = std::max(0.0, agent.food - kInnovationFoodCost);
        Cell& cell = grid_.at(agent.x, agent.y);
        cell.food_capacity += 1.0;
        agent.innovated = true;
        ++total_innovations_;
        ++period_innovations_;
        std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id
                  << " 陷入绝境，放弃迁徙，开始钻研提升土地肥力（格子 ("
                  << agent.x << "," << agent.y << ") 上限 +1.0）。\n";
        std::cout << "[Tick " << current_tick_
                  << "] 陷入绝境的 Agent 突破了惯性，实现了土地改良（Innovate）。\n";
    }

    void forage_and_eat(size_t index) {
        Agent& agent = agents_[index];
        Cell& cell = grid_.at(agent.x, agent.y);
        const double gathered = std::min(cell.food, kNeedPerTick * 1.5);
        cell.food -= gathered;
        agent.food += gathered;

        const double eaten = std::min(agent.food, kNeedPerTick);
        agent.food -= eaten;
        agent.food = std::min(8.0, agent.food);
        if (eaten + 1e-9 >= kNeedPerTick) {
            agent.sat_survival = clamp01(agent.sat_survival + 0.12);
            agent.starve_ticks = 0;
        } else {
            agent.sat_survival = clamp01(agent.sat_survival - 0.16);
            ++agent.starve_ticks;
        }

        if (agent.sat_survival <= 0.0 && agent.food <= 0.01) {
            die_agent(index, false);
        }
    }

    void maybe_metabolize(size_t index) {
        Agent& agent = agents_[index];
        const double gap = 1.0 - agent.sat_survival;
        const int crowd = grid_.crowd(agent.x, agent.y, agents_);
        const double crowding = std::max(0, crowd - kCrowdLimit) * kCrowdPressure;
        const double pressure = gap * agent.pref_survival * 10.0 + crowding;
        const double threshold = kThetaMeta * agent.inertia;
        if (pressure + 1e-9 < threshold) return;
        if (current_tick_ - agent.last_action_tick < 3) return;

        std::string reason = "因缺粮";
        if (crowding > 0.0) reason += "与拥挤";
        reason += "，生存压力 P(" + format(pressure) +
                  ") > 惯性 I(" + format(agent.inertia) + ")";

        const double current_score = cell_score(agent.x, agent.y, agent);
        int target_x = agent.x;
        int target_y = agent.y;
        double target_score = current_score;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                const int nx = agent.x + dx;
                const int ny = agent.y + dy;
                if (nx < 0 || nx >= kGridWidth || ny < 0 || ny >= kGridHeight) continue;
                if (nx == agent.x && ny == agent.y) continue;
                const double score = cell_score(nx, ny, agent);
                if (score > target_score + 1e-9 ||
                    (std::abs(score - target_score) < 1e-9 &&
                     std::make_pair(nx, ny) < std::make_pair(target_x, target_y))) {
                    target_score = score;
                    target_x = nx;
                    target_y = ny;
                }
            }
        }

        Agent* raid_target = nullptr;
        double raid_value = -std::numeric_limits<double>::infinity();
        for (Agent& other : agents_) {
            if (!other.alive || other.id == agent.id) continue;
            if (!adjacent(agent, other)) continue;
            if (other.food < 1.0) continue;
            const double value = other.food + other.sat_security * 0.5;
            if (value > raid_value ||
                (std::abs(value - raid_value) < 1e-9 &&
                 (raid_target == nullptr || other.id < raid_target->id))) {
                raid_value = value;
                raid_target = &other;
            }
        }

        const bool desperate = agent.food < 1.0 && agent.inertia > 10.0 &&
                               raid_target == nullptr && !agent.innovated;
        const double innovate_utility = desperate
            ? 2.5 + (1.0 - agent.food) * 0.4 + agent.pref_survival * 0.2
            : -1.0;
        const double migrate_utility =
            agent.inertia > 10.0
                ? -1.0
                : (target_score > current_score + 0.75
                       ? target_score * 0.25 + 0.10
                       : -1.0);
        const double local_food = grid_.at(agent.x, agent.y).food;
        const double hold_utility = current_score * 0.30 + agent.sat_security * 0.25 +
                                    agent.food * 0.35 + std::min(0.8, local_food * 0.4) +
                                    0.35;
        const double raid_utility = raid_target == nullptr
                                        ? -1.0
                                        : (0.75 + raid_target->food * 0.55 +
                                           (1.0 - agent.sat_security) * 0.50 +
                                           crowding * 0.40) * agent.pref_raid;

        if (innovate_utility >= raid_utility && innovate_utility >= migrate_utility &&
            innovate_utility >= hold_utility) {
            innovate(index);
        } else if (raid_utility >= migrate_utility && raid_utility >= hold_utility) {
            raid(agent, *raid_target, reason, raid_utility);
        } else if (agent.stay_ticks >= 10 && agent.inertia > 5.0) {
            hold(agent, reason, hold_utility);
        } else if (migrate_utility >= hold_utility) {
            migrate(agent, target_x, target_y, reason, migrate_utility);
        } else {
            hold(agent, reason, hold_utility);
        }
    }

    double cell_score(int x, int y, const Agent& agent) const {
        const Cell& cell = grid_.at(x, y);
        const int crowd = grid_.crowd(x, y, agents_);
        const double distance = std::hypot(static_cast<double>(x - agent.x),
                                           static_cast<double>(y - agent.y));
        return cell.food + cell.yield * 2.0 - crowd * 0.6 - distance * 0.1;
    }

    void migrate(Agent& agent, int x, int y, const std::string& reason, double utility) {
        (void)utility;
        if (x == agent.x && y == agent.y) {
            hold(agent, reason, utility);
            return;
        }
        const int old_x = agent.x;
        const int old_y = agent.y;
        agent.x = x;
        agent.y = y;
        agent.last_action_tick = current_tick_;
        agent.food *= 0.85;
        agent.contact_freq.clear();
        agent.stay_ticks = 0;
        agent.inertia = 1.0 + agent.food;
        agent.high_inertia_logged = false;
        agent.sat_security = clamp01(agent.sat_security - 0.05);
        ++culture_.migrate;
        ++total_migrations_;
        std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id << " " << reason
                  << "，决定从 (" << old_x << "," << old_y << ") 前往 (" << x << "," << y
                  << ") 寻找食物。\n";
    }

    void raid(Agent& agent, Agent& target, const std::string& reason, double utility) {
        (void)utility;
        agent.last_action_tick = current_tick_;
        const double stolen = std::min(target.food, 0.6);
        target.food -= stolen;
        agent.food += stolen;
        target.sat_security = clamp01(target.sat_security - 0.25);
        agent.sat_security = clamp01(agent.sat_security - 0.05);
        ++culture_.raid;
        ++total_raids_;

        const int crowd = grid_.crowd(agent.x, agent.y, agents_);
        if (crowd > kCrowdLimit) {
            const std::pair<int, int> region(agent.x, agent.y);
            if (logged_riot_regions_.insert(region).second) {
                std::cout << "[Tick " << current_tick_ << "] （区域 (" << agent.x << ","
                          << agent.y << ")）爆发拥挤内乱，Agent " << agent.id
                          << " 袭击了 Agent " << target.id << "。\n";
                ++crowd_riots_;
            }
        } else {
            std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id << " " << reason
                      << "，选择掠夺 Agent " << target.id << " 的 " << format(stolen)
                      << " 粮食。\n";
        }

        agent.contact_freq.clear();
        target.contact_freq.clear();
    }

    void hold(Agent& agent, const std::string& reason, double utility) {
        (void)utility;
        agent.last_action_tick = current_tick_;
        agent.sat_security = clamp01(agent.sat_security + 0.02);
        ++culture_.hold;
        ++total_holds_;
        std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id << " " << reason
                  << "，决定死守 (" << agent.x << "," << agent.y << ")。\n";
    }

    void settle_culture(int tick) {
        const int total = culture_.total();
        const double share_ratio = total == 0 ? 0.0 : static_cast<double>(culture_.share) / total;
        const double agri_ratio = total == 0 ? 0.0 : static_cast<double>(culture_.hold) / total;
        const double martial_ratio = total == 0 ? 0.0 : static_cast<double>(culture_.raid) / total;
        const double mobile_ratio = total == 0 ? 0.0 : static_cast<double>(culture_.migrate) / total;
        culture_share_ = share_ratio;
        culture_agri_ = agri_ratio;
        culture_martial_ = martial_ratio;
        culture_mobile_ = mobile_ratio;

        if (period_natural_deaths_ > 0) {
            std::cout << "[Tick " << tick
                      << "] 发生世代更替，新生代文化倾向发生变化。\n";
        }
        int alive_count = 0;
        for (const Agent& agent : agents_) {
            if (agent.alive) ++alive_count;
        }
        std::cout << "[Tick " << tick << "] 文化统计：存活 " << alive_count
                  << " / 自然死亡 " << period_natural_deaths_
                  << " / 饿死 " << period_starvation_deaths_
                  << " / 创新 " << period_innovations_ << "；分享 " << culture_.share
                  << " 次 / 掠夺 " << culture_.raid << " 次 / 迁徙 " << culture_.migrate
                  << " 次；文化沉淀：协作 " << format(share_ratio * 100.0) << "% / 重农 "
                  << format(agri_ratio * 100.0) << "% / 尚武 "
                  << format(martial_ratio * 100.0) << "% / 迁徙 "
                  << format(mobile_ratio * 100.0) << "%，文化向“" << dominant_culture()
                  << "”倾斜。\n";

        const double survival_shift = 0.05 * share_ratio - 0.10 * martial_ratio;
        const double raid_shift = 0.15 * martial_ratio - 0.05 * share_ratio;
        const double cooperate_shift = 0.08 * share_ratio - 0.04 * martial_ratio;
        double survival_sum = 0.0;
        double raid_sum = 0.0;
        double cooperate_sum = 0.0;
        int alive = 0;
        for (Agent& agent : agents_) {
            if (!agent.alive) continue;
            agent.pref_survival = std::max(0.6, std::min(1.6,
                agent.pref_survival + survival_shift));
            agent.pref_raid = std::max(0.4, std::min(2.0, agent.pref_raid + raid_shift));
            agent.pref_cooperate = std::max(0.2, std::min(2.0,
                agent.pref_cooperate + cooperate_shift));
            survival_sum += agent.pref_survival;
            raid_sum += agent.pref_raid;
            cooperate_sum += agent.pref_cooperate;
            ++alive;
        }
        std::cout << "下一代偏好：pref_survival 平均 "
                  << format(alive == 0 ? 0.0 : survival_sum / alive)
                  << "，pref_raid 平均 " << format(alive == 0 ? 0.0 : raid_sum / alive)
                  << "，pref_cooperate 平均 "
                  << format(alive == 0 ? 0.0 : cooperate_sum / alive) << "。\n";
        period_natural_deaths_ = 0;
        period_starvation_deaths_ = 0;
        period_innovations_ = 0;
        culture_.reset();
    }

    std::string dominant_culture() const {
        std::string dominant = "重农";
        double best = culture_agri_;
        if (culture_martial_ > best) {
            best = culture_martial_;
            dominant = "尚武";
        }
        if (culture_mobile_ > best) {
            best = culture_mobile_;
            dominant = "迁徙";
        }
        if (culture_share_ > best) dominant = "协作";
        return dominant;
    }

    void maybe_log_famine(int tick) {
        int alive = 0;
        double sat_sum = 0.0;
        for (const Agent& agent : agents_) {
            if (!agent.alive) continue;
            ++alive;
            sat_sum += agent.sat_survival;
        }
        const double average_sat = alive == 0 ? 0.0 : sat_sum / alive;
        if (deaths_ >= 5 || average_sat < 0.45) {
            std::cout << "[Tick " << tick << "] 全区爆发饥荒，压力 P 飙升，大量 Agent 发生相变"
                      << "（死亡或迁徙），文化向“" << dominant_culture() << "”倾斜。\n";
        }
    }

    void print_summary() const {
        int alive = 0;
        double food_sum = 0.0;
        double sat_sum = 0.0;
        double inertia_sum = 0.0;
        int in_fertile = 0;
        for (const Agent& agent : agents_) {
            if (!agent.alive) continue;
            ++alive;
            food_sum += agent.food;
            sat_sum += agent.sat_survival;
            inertia_sum += agent.inertia;
            if (agent.x >= 5 && agent.y >= 5) ++in_fertile;
        }

        std::cout << "\n=== Summary ===\n";
        std::cout << "alive=" << alive << " dead=" << deaths_
                  << " migrations=" << total_migrations_ << " raids=" << total_raids_
                  << " holds=" << total_holds_ << " shares=" << total_shares_ << "\n";
        std::cout << "births=" << total_births_ << " natural_deaths=" << total_natural_deaths_
                  << " starvation_deaths=" << total_starvation_deaths_
                  << " innovations=" << total_innovations_ << "\n";
        std::cout << "dependencies=" << dependency_logs_
                  << " high_inertia=" << high_inertia_logs_
                  << " crowd_riots=" << crowd_riots_ << "\n";
        std::cout << "average_food=" << format(alive == 0 ? 0.0 : food_sum / alive)
                  << " average_survival_sat=" << format(alive == 0 ? 0.0 : sat_sum / alive)
                  << " average_inertia=" << format(alive == 0 ? 0.0 : inertia_sum / alive)
                  << " agents_in_fertile_region=" << in_fertile << "\n";
        std::cout << "culture: 协作 " << format(culture_share_ * 100.0) << "% / 重农 "
                  << format(culture_agri_ * 100.0) << "% / 尚武 "
                  << format(culture_martial_ * 100.0) << "% / 迁徙 "
                  << format(culture_mobile_ * 100.0) << "%\n";
        std::cout << "grid_food=" << format(grid_.total_food()) << "\n";
        std::cout << "phase_transition="
                  << (total_migrations_ + total_raids_ + total_holds_ + total_shares_ +
                              total_innovations_ > 0
                          ? "yes"
                          : "no")
                  << "\n";
    }

    static std::string format(double value) {
        std::ostringstream stream;
        stream << std::fixed << std::setprecision(2) << value;
        return stream.str();
    }
};

}  // namespace sandbox

int main(int argc, char** argv) {
    int seed = 12345;
    int ticks = sandbox::kDefaultTicks;
    if (argc > 1) seed = std::atoi(argv[1]);
    if (argc > 2) ticks = std::atoi(argv[2]);
    if (ticks < 1) ticks = sandbox::kDefaultTicks;

    sandbox::Sandbox simulation(seed, ticks);
    simulation.run();
    return 0;
}
