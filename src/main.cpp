#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using std::string;
using Money = long double;

// Only indexes and the login stack stay in memory; records are read on demand.
template<class T> class RecordFile {
    FILE *file;
public:
    std::size_t size;
    explicit RecordFile(const char *path) {
        file = std::fopen(path, "r+b");
        if (!file) file = std::fopen(path, "w+b");
        if (!file) throw std::runtime_error("Cannot open database");
        std::fseek(file, 0, SEEK_END);
        size = std::ftell(file) / sizeof(T);
    }
    ~RecordFile() { std::fclose(file); }
    T get(std::size_t id) {
        T result{};
        std::fseek(file, static_cast<long>(id * sizeof(T)), SEEK_SET);
        if (std::fread(&result, sizeof(T), 1, file) != 1)
            throw std::runtime_error("Cannot read database");
        return result;
    }
    void put(std::size_t id, const T &value) {
        std::fseek(file, static_cast<long>(id * sizeof(T)), SEEK_SET);
        if (std::fwrite(&value, sizeof(T), 1, file) != 1)
            throw std::runtime_error("Cannot write database");
        std::fflush(file);
    }
    int append(const T &value) {
        int id = static_cast<int>(size++);
        put(id, value);
        return id;
    }
};

struct Account {
    char id[31]{}, password[31]{}, name[31]{};
    int privilege = 0;
    bool active = true;
};
struct Book {
    char isbn[21]{}, name[61]{}, author[61]{}, keywords[61]{};
    Money price = 0;
    std::int64_t stock = 0;
};
struct Finance { Money income = 0, expense = 0; };
struct Session { int account, privilege, book = -1; };
struct Invalid {};
void require(bool condition) { if (!condition) throw Invalid{}; }

bool visible(const string &s, std::size_t limit, bool quotes = true) {
    if (s.empty() || s.size() > limit) return false;
    for (unsigned char c : s)
        if (c < 33 || c > 126 || (!quotes && c == '"')) return false;
    return true;
}
bool identifier(const string &s) {
    if (!visible(s, 30)) return false;
    for (char c : s)
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'z') &&
            !(c >= 'A' && c <= 'Z') && c != '_') return false;
    return true;
}
std::int64_t integer(const string &s) {
    require(!s.empty() && s.size() <= 10);
    std::int64_t result = 0;
    for (char c : s) {
        require(c >= '0' && c <= '9');
        result = result * 10 + c - '0';
    }
    require(result <= 2147483647);
    return result;
}
Money money(const string &s) {
    require(!s.empty() && s.size() <= 13);
    std::size_t dot = s.find('.');
    require(dot != 0 && (dot == string::npos ||
            (dot + 1 < s.size() && s.size() - dot - 1 <= 2)));
    Money result = 0, divisor = 1;
    bool fraction = false;
    for (char c : s) {
        if (c == '.') { require(!fraction); fraction = true; }
        else {
            require(c >= '0' && c <= '9');
            result = result * 10 + c - '0';
            if (fraction) divisor *= 10;
        }
    }
    return result / divisor;
}
std::vector<string> keywords(const string &s) {
    std::vector<string> result;
    std::size_t start = 0;
    while (start < s.size()) {
        auto end = s.find('|', start);
        if (end == string::npos) end = s.size();
        result.push_back(s.substr(start, end - start));
        start = end + 1;
    }
    return result;
}
struct Parameter { string key, value; Money price = 0; };
Parameter parameter(const string &s) {
    auto pos = s.find('=');
    require(pos != string::npos);
    Parameter p{s.substr(0, pos), s.substr(pos + 1), 0};
    if (p.key == "-ISBN") require(visible(p.value, 20));
    else if (p.key == "-price") p.price = money(p.value);
    else {
        require(p.key == "-name" || p.key == "-author" || p.key == "-keyword");
        require(p.value.size() >= 3 && p.value.front() == '"' && p.value.back() == '"');
        p.value = p.value.substr(1, p.value.size() - 2);
        require(visible(p.value, 60, false));
        if (p.key == "-keyword") {
            require(p.value.front() != '|' && p.value.back() != '|');
            std::set<string> distinct;
            for (const auto &k : keywords(p.value))
                require(!k.empty() && distinct.insert(k).second);
        }
    }
    return p;
}

class Store {
    RecordFile<Account> accounts{"accounts.dat"};
    RecordFile<Book> books{"books.dat"};
    RecordFile<Finance> finances{"finance.dat"};
    std::unordered_map<string, int> users;
    std::map<string, int> isbns;
    using Index = std::unordered_map<string, std::set<int>>;
    Index names, authors, tags;
    std::vector<Session> stack;
    FILE *audit = nullptr;

    int privilege() const { return stack.empty() ? 0 : stack.back().privilege; }
    void access(int level) const { require(privilege() >= level); }
    static void remove(Index &index, const string &key, int id) {
        auto it = index.find(key);
        if (it != index.end()) {
            it->second.erase(id);
            if (it->second.empty()) index.erase(it);
        }
    }
    void indexBook(int id, const Book &b, bool add) {
        if (add) {
            isbns[b.isbn] = id;
            if (*b.name) names[b.name].insert(id);
            if (*b.author) authors[b.author].insert(id);
            for (const auto &k : keywords(b.keywords)) tags[k].insert(id);
        } else {
            isbns.erase(b.isbn);
            remove(names, b.name, id);
            remove(authors, b.author, id);
            for (const auto &k : keywords(b.keywords)) remove(tags, k, id);
        }
    }
    void transaction(Money income, Money expense) {
        Finance f = finances.size ? finances.get(finances.size - 1) : Finance{};
        f.income += income;
        f.expense += expense;
        finances.append(f);
        Account actor = accounts.get(stack.back().account);
        std::fprintf(audit, "%s\ttransaction\t+ %.2Lf - %.2Lf\n",
                     actor.id, income, expense);
    }
    void printBook(int id) {
        Book b = books.get(id);
        std::cout << b.isbn << '\t' << b.name << '\t' << b.author << '\t'
                  << b.keywords << '\t' << b.price << '\t' << b.stock << '\n';
    }
    void printFinance(std::size_t count) {
        Finance sum = finances.size ? finances.get(finances.size - 1) : Finance{};
        if (count < finances.size) {
            Finance previous = finances.get(finances.size - count - 1);
            sum.income -= previous.income;
            sum.expense -= previous.expense;
        }
        std::cout << "+ " << sum.income << " - " << sum.expense << '\n';
    }
public:
    Store() {
        if (accounts.size == 0) {
            Account root;
            std::strcpy(root.id, "root"); std::strcpy(root.password, "sjtu");
            std::strcpy(root.name, "root"); root.privilege = 7;
            accounts.append(root);
        }
        for (std::size_t i = 0; i < accounts.size; ++i) {
            Account a = accounts.get(i);
            if (a.active) users[a.id] = static_cast<int>(i);
        }
        for (std::size_t i = 0; i < books.size; ++i) indexBook(i, books.get(i), true);
        audit = std::fopen("audit.dat", "a+b");
        if (!audit) throw std::runtime_error("Cannot open audit log");
    }
    ~Store() { std::fclose(audit); }
    bool execute(const std::vector<string> &v) {
        if (v.empty()) return true;
        const string &cmd = v[0];
        const std::size_t n = v.size();
        if (cmd == "quit" || cmd == "exit") { require(n == 1); return false; }
        if (cmd == "su") {
            require(n == 2 || n == 3); require(identifier(v[1]));
            auto it = users.find(v[1]); require(it != users.end());
            Account a = accounts.get(it->second);
            if (n == 3) require(identifier(v[2]) && v[2] == a.password);
            else require(privilege() > a.privilege);
            stack.push_back({it->second, a.privilege, -1});
        } else if (cmd == "logout") {
            access(1); require(n == 1); stack.pop_back();
        } else if (cmd == "register" || cmd == "useradd") {
            bool employee = cmd == "useradd";
            require(n == (employee ? 5U : 4U));
            int level = 1;
            if (employee) {
                access(3);
                require(v[3] == "1" || v[3] == "3" || v[3] == "7");
                level = v[3][0] - '0'; require(level < privilege());
            }
            require(identifier(v[1]) && identifier(v[2]) && visible(v.back(), 30));
            require(users.find(v[1]) == users.end());
            Account a;
            std::strcpy(a.id, v[1].c_str()); std::strcpy(a.password, v[2].c_str());
            std::strcpy(a.name, v.back().c_str()); a.privilege = level;
            users[v[1]] = accounts.append(a);
        } else if (cmd == "passwd") {
            access(1); require(n == 3 || n == 4);
            for (std::size_t i = 1; i < n; ++i) require(identifier(v[i]));
            auto it = users.find(v[1]); require(it != users.end());
            Account a = accounts.get(it->second);
            if (n == 3) access(7); else require(v[2] == a.password);
            std::strcpy(a.password, v.back().c_str()); accounts.put(it->second, a);
        } else if (cmd == "delete") {
            access(7); require(n == 2 && identifier(v[1]));
            auto it = users.find(v[1]); require(it != users.end());
            for (const auto &s : stack) require(s.account != it->second);
            Account a = accounts.get(it->second); a.active = false;
            accounts.put(it->second, a); users.erase(it);
        } else if (cmd == "show" && n >= 2 && v[1] == "finance") {
            access(7); require(n == 2 || n == 3);
            std::size_t count = n == 3 ? integer(v[2]) : finances.size;
            require(count <= finances.size);
            if (n == 3 && count == 0) std::cout << '\n'; else printFinance(count);
        } else if (cmd == "show") {
            access(1); require(n == 1 || n == 2);
            if (n == 1) {
                if (isbns.empty()) std::cout << '\n';
                for (const auto &entry : isbns) printBook(entry.second);
            } else {
                auto p = parameter(v[1]); require(p.key != "-price");
                std::map<string, int> matches;
                if (p.key == "-ISBN") {
                    auto it = isbns.find(p.value);
                    if (it != isbns.end()) matches.insert(*it);
                } else {
                    if (p.key == "-keyword") require(p.value.find('|') == string::npos);
                    Index &index = p.key == "-name" ? names : p.key == "-author" ? authors : tags;
                    auto it = index.find(p.value);
                    if (it != index.end())
                        for (int id : it->second) matches[books.get(id).isbn] = id;
                }
                if (matches.empty()) std::cout << '\n';
                for (const auto &entry : matches) printBook(entry.second);
            }
        } else if (cmd == "select") {
            access(3); require(n == 2 && visible(v[1], 20));
            auto it = isbns.find(v[1]);
            if (it == isbns.end()) {
                Book b; std::strcpy(b.isbn, v[1].c_str());
                int id = books.append(b); indexBook(id, b, true); stack.back().book = id;
            } else stack.back().book = it->second;
        } else if (cmd == "modify") {
            access(3); require(n >= 2 && stack.back().book != -1);
            int id = stack.back().book;
            Book before = books.get(id), after = before;
            std::set<string> seen;
            for (std::size_t i = 1; i < n; ++i) {
                auto p = parameter(v[i]); require(seen.insert(p.key).second);
                if (p.key == "-ISBN") {
                    require(isbns.find(p.value) == isbns.end());
                    std::strcpy(after.isbn, p.value.c_str());
                } else if (p.key == "-name") std::strcpy(after.name, p.value.c_str());
                else if (p.key == "-author") std::strcpy(after.author, p.value.c_str());
                else if (p.key == "-keyword") std::strcpy(after.keywords, p.value.c_str());
                else after.price = p.price;
            }
            books.put(id, after); indexBook(id, before, false); indexBook(id, after, true);
        } else if (cmd == "buy") {
            access(1); require(n == 3 && visible(v[1], 20));
            auto quantity = integer(v[2]); require(quantity > 0);
            auto it = isbns.find(v[1]); require(it != isbns.end());
            Book b = books.get(it->second); require(b.stock >= quantity);
            Money total = b.price * quantity; b.stock -= quantity;
            books.put(it->second, b); transaction(total, 0); std::cout << total << '\n';
        } else if (cmd == "import") {
            access(3); require(n == 3 && stack.back().book != -1);
            auto quantity = integer(v[1]); Money total = money(v[2]);
            require(quantity > 0 && total > 0);
            int id = stack.back().book; Book b = books.get(id); b.stock += quantity;
            books.put(id, b); transaction(0, total);
        } else if (cmd == "report") {
            access(7); require(n == 2 && (v[1] == "finance" || v[1] == "employee"));
            if (v[1] == "finance") {
                std::cout << "Transaction\tIncome\tExpenditure\n";
                Finance previous{};
                for (std::size_t i = 0; i < finances.size; ++i) {
                    Finance current = finances.get(i);
                    std::cout << i + 1 << '\t' << current.income - previous.income
                              << '\t' << current.expense - previous.expense << '\n';
                    previous = current;
                }
                printFinance(finances.size);
            }
            else printLog();
        } else if (cmd == "log") {
            access(7); require(n == 1); printLog();
        } else throw Invalid{};
        return true;
    }
    void printLog() {
        std::fflush(audit); std::rewind(audit);
        char buffer[4096];
        while (auto count = std::fread(buffer, 1, sizeof(buffer), audit))
            std::cout.write(buffer, count);
        std::fseek(audit, 0, SEEK_END);
    }
    void run(const string &line, bool &running) {
        string actor = stack.empty() ? "guest" : accounts.get(stack.back().account).id;
        std::vector<string> tokens;
        std::size_t pos = 0;
        while (pos < line.size()) {
            if (line[pos] == ' ') { ++pos; continue; }
            auto end = line.find(' ', pos);
            if (end == string::npos) end = line.size();
            tokens.push_back(line.substr(pos, end - pos)); pos = end;
        }
        try {
            running = execute(tokens);
            if (!tokens.empty()) {
                // Passwords are excluded from the persistent audit trail.
                std::fprintf(audit, "%s\t%s", actor.c_str(), tokens[0].c_str());
                for (std::size_t i = 1; i < tokens.size(); ++i) {
                    bool secret = (tokens[0] == "su" && i == 2) ||
                                  ((tokens[0] == "register" || tokens[0] == "useradd") && i == 2) ||
                                  (tokens[0] == "passwd" && i >= 2);
                    std::fprintf(audit, " %s", secret ? "[redacted]" : tokens[i].c_str());
                }
                std::fputc('\n', audit);
                std::fflush(audit);
            }
        } catch (const Invalid &) { std::cout << "Invalid\n"; }
    }
};

int main() {
    std::ios::sync_with_stdio(false); std::cin.tie(nullptr);
    std::cout << std::fixed << std::setprecision(2);
    Store store;
    string line; bool running = true;
    while (running && std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        store.run(line, running);
    }
}
