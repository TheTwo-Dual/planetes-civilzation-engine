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
constexpr double kNeedPerTick = 0.8;
constexpr double kContactRadius = 1.0;

double clamp01(double value) {
    if (value < 0.0) return 0.0;
    if (value > 1.0) return 1.0;
    return value;
}

struct Cell {
    double food = 0.0;
    double yield = 0.0;
};

struct Agent {
    int id = 0;
    int x = 0;
    int y = 0;
    double food = 1.0;
    double inertia = 10.0;
    double sat_survival = 1.0;
    double sat_security = 1.0;
    double pref_survival = 1.0;
    bool alive = true;
    int starve_ticks = 0;
    int last_action_tick = -100;
    std::unordered_map<int, double> contact_freq;

    double get_distance(int other_id) const {
        auto it = contact_freq.find(other_id);
        const double frequency = it == contact_freq.end() ? 0.0 : it->second;
        return 1.0 / (frequency + 0.1);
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
                cells_[y][x].yield = std::max(0.03, 0.40 + 0.30 * fertile + noise(rng));
                cells_[y][x].food = 0.8 + 1.5 * fertile + initial(rng) * 0.25;
            }
        }
    }

    void regenerate() {
        for (int y = 0; y < kGridHeight; ++y) {
            for (int x = 0; x < kGridWidth; ++x) {
                cells_[y][x].food = std::min(5.0, cells_[y][x].food + cells_[y][x].yield);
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

    int total() const { return hold + migrate + raid; }
    void reset() { hold = migrate = raid = 0; }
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

            for (Agent& agent : agents_) {
                if (!agent.alive) continue;
                forage_and_eat(agent);
                if (!agent.alive) continue;
                maybe_metabolize(agent);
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
    int deaths_ = 0;
    double culture_agri_ = 0.0;
    double culture_martial_ = 0.0;
    double culture_mobile_ = 0.0;

    void seed_agents() {
        std::uniform_int_distribution<int> jitter(-1, 1);
        std::uniform_real_distribution<double> food(1.0, 2.5);
        std::uniform_real_distribution<double> sat(0.60, 0.90);
        std::uniform_real_distribution<double> pref(1.0, 1.4);

        const int centers[5][2] = {{2, 2}, {2, 7}, {5, 5}, {7, 2}, {7, 7}};
        for (int i = 0; i < kAgentCount; ++i) {
            Agent agent;
            agent.id = i;
            const int center = i % 5;
            agent.x = std::max(0, std::min(kGridWidth - 1, centers[center][0] + jitter(rng_)));
            agent.y = std::max(0, std::min(kGridHeight - 1, centers[center][1] + jitter(rng_)));
            agent.food = food(rng_);
            agent.sat_survival = sat(rng_);
            agent.sat_security = sat(rng_);
            agent.pref_survival = pref(rng_);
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

    void forage_and_eat(Agent& agent) {
        Cell& cell = grid_.at(agent.x, agent.y);
        const double gathered = std::min(cell.food, kNeedPerTick * 1.5);
        cell.food -= gathered;
        agent.food += gathered;

        const double eaten = std::min(agent.food, kNeedPerTick);
        agent.food -= eaten;
        if (eaten + 1e-9 >= kNeedPerTick) {
            agent.sat_survival = clamp01(agent.sat_survival + 0.10);
            agent.starve_ticks = 0;
        } else {
            agent.sat_survival = clamp01(agent.sat_survival - 0.18);
            ++agent.starve_ticks;
        }

        if (agent.sat_survival <= 0.0 && agent.food <= 0.01) {
            agent.alive = false;
            ++deaths_;
            std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id
                      << " 因长期缺粮死亡。\n";
        }
    }

    void maybe_metabolize(Agent& agent) {
        const double gap = 1.0 - agent.sat_survival;
        const double pressure = gap * agent.pref_survival * 10.0;
        const double threshold = kThetaMeta * agent.inertia;
        if (pressure + 1e-9 < threshold) return;
        if (current_tick_ - agent.last_action_tick < 3) return;

        const std::string reason = "因缺粮，生存压力 P(" + format(pressure) +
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
            const double value = other.food + other.sat_security * 0.5;
            if (value > raid_value ||
                (std::abs(value - raid_value) < 1e-9 &&
                 (raid_target == nullptr || other.id < raid_target->id))) {
                raid_value = value;
                raid_target = &other;
            }
        }

        const double migrate_utility =
            target_score > current_score + 0.75 ? target_score * 0.25 + 0.10 : -1.0;
        const double local_food = grid_.at(agent.x, agent.y).food;
        const double hold_utility = current_score * 0.30 + agent.sat_security * 0.25 +
                                    agent.food * 0.35 + std::min(0.8, local_food * 0.4) +
                                    0.35;
        const double raid_utility = raid_target == nullptr
                                        ? -1.0
                                        : 0.75 + raid_target->food * 0.55 +
                                              (1.0 - agent.sat_security) * 0.50;

        if (raid_utility >= migrate_utility && raid_utility >= hold_utility) {
            raid(agent, *raid_target, reason, raid_utility);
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
        std::cout << "[Tick " << current_tick_ << "] Agent " << agent.id << " " << reason
                  << "，选择掠夺 Agent " << target.id << " 的 " << format(stolen)
                  << " 粮食。\n";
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
        if (total == 0) {
            std::cout << "[Tick " << tick << "] 文化沉淀：本周期没有发生相变行为，文化保持稳态。\n";
            culture_.reset();
            return;
        }
        culture_agri_ = static_cast<double>(culture_.hold) / total;
        culture_martial_ = static_cast<double>(culture_.raid) / total;
        culture_mobile_ = static_cast<double>(culture_.migrate) / total;

        const std::string dominant = dominant_culture();

        std::cout << "[Tick " << tick << "] 文化沉淀：重农 " << format(culture_agri_ * 100.0)
                  << "% / 尚武 " << format(culture_martial_ * 100.0) << "% / 迁徙 "
                  << format(culture_mobile_ * 100.0) << "%，文化向“" << dominant << "”倾斜。\n";

        const double shift = 0.12 * (culture_agri_ - culture_mobile_);
        for (Agent& agent : agents_) {
            if (!agent.alive) continue;
            agent.pref_survival = std::max(0.8, std::min(1.6, agent.pref_survival + shift));
        }
        culture_.reset();
    }

    std::string dominant_culture() const {
        std::string dominant = "重农";
        double best = culture_agri_;
        if (culture_martial_ > best) {
            best = culture_martial_;
            dominant = "尚武";
        }
        if (culture_mobile_ > best) dominant = "迁徙";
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
        int in_fertile = 0;
        for (const Agent& agent : agents_) {
            if (!agent.alive) continue;
            ++alive;
            food_sum += agent.food;
            sat_sum += agent.sat_survival;
            if (agent.x >= 5 && agent.y >= 5) ++in_fertile;
        }

        std::cout << "\n=== Summary ===\n";
        std::cout << "alive=" << alive << " dead=" << deaths_
                  << " migrations=" << total_migrations_ << " raids=" << total_raids_
                  << " holds=" << total_holds_ << "\n";
        std::cout << "average_food=" << format(alive == 0 ? 0.0 : food_sum / alive)
                  << " average_survival_sat=" << format(alive == 0 ? 0.0 : sat_sum / alive)
                  << " agents_in_fertile_region=" << in_fertile << "\n";
        std::cout << "culture: 重农 " << format(culture_agri_ * 100.0) << "% / 尚武 "
                  << format(culture_martial_ * 100.0) << "% / 迁徙 "
                  << format(culture_mobile_ * 100.0) << "%\n";
        std::cout << "grid_food=" << format(grid_.total_food()) << "\n";
        std::cout << "phase_transition=" << (total_migrations_ + total_raids_ + total_holds_ > 0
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
