// Octane - Favorites: the rows you use most, from any page, on one page at the top of the main menu.
//
// Add a Favorite, go to the row on any page and press Enter (on a link, Right adds the page it opens). The row on the
// Favorites page is the same row: it's copied from its page each time Favorites opens, so it has the same value, limits,
// EXP badge and action, and Remember My Options keeps it as before. Rows are found the way Key Bindings finds them, by
// page name and English label, so a language switch or an update that moves a row within its page keeps them.
//
// Rows of a page that shows one picked thing (a saved location, a race, a clothing category) can't be added: which
// thing it is isn't part of the row. The link to it can.
// Kept in settings.ini as favorite.N=<page>|<row>|<page title>. UI fiber only.
#include "kerosene.h"

namespace favorites {
namespace {
constexpr const char* kPrefix = "favorite.";
constexpr size_t kMax = 30;
struct Fav {
    std::string page, row, title;  // ui::pageName of its page, the row's English label, the page's English title
};
std::vector<Fav> g_favs;
int g_menu = -1, g_editMenu = -1;

std::wstring path() { return util::dataDir() + L"settings.ini"; }
std::string clean(std::string s) {  // as Key Bindings writes its rows
    for (char& c : s)
        if (c == '|' || c == '=' || c == '\n' || c == '\r') c = ' ';
    return s;
}
bool savable(const std::string& s) { return !s.empty() && clean(s) == s && util::trim(s) == s; }

void save() {
    util::Ini ini;
    ini.load(path());
    std::vector<std::pair<std::string, std::string>> kept;
    for (auto& kv : ini.kv)
        if (kv.first.rfind(kPrefix, 0) != 0) kept.push_back(kv);
    ini.kv = std::move(kept);
    for (size_t i = 0; i < g_favs.size(); ++i)
        ini.set(kPrefix + std::to_string(i + 1), g_favs[i].page + "|" + g_favs[i].row + "|" + clean(g_favs[i].title));
    ini.save(path(), nullptr);
    settingsm::save();  // rewrites the file with its header, keeping the keys it doesn't own
}

void add(int menu, int index) {
    const ui::Menu& m = ui::get(menu);
    if (index < 0 || index >= int(m.items.size())) return;
    const ui::Item it = m.items[size_t(index)];
    if (menu == g_menu || menu == g_editMenu) return util::notify("That row is on Favorites already");
    if (!ui::runnable(it) || it.key.empty()) return util::notify("%s can't be a favorite: it only shows something", it.label.c_str());
    if (it.badge == ui::Badge::NA) return util::notify("%s: not available in this game build", it.label.c_str());
    const std::string page = ui::pageName(menu);
    if (m.title != m.madeAs || !savable(page) || !savable(it.key))
        return util::notify("%s can't be a favorite: this page changes with what you pick. Add a link to it instead", it.label.c_str());
    for (const Fav& f : g_favs)
        if (f.page == page && f.row == it.key) return util::notify("%s is a favorite already", it.label.c_str());
    g_favs.push_back({page, it.key, m.title});
    save();
    util::notify("%s added to Favorites", it.label.c_str());
}

void startAdd() {
    if (g_favs.size() >= kMax) return util::notify("At most %d favorites: remove one first", int(kMax));
    util::notify("Go to the row you want, on any page, and press Enter (Right on a link adds its page)");
    ui::PickText t;
    t.enter = "Enter: Add This Row";
    t.a = "A: Add This Row";
    t.link = "Add This Page";
    t.cancelled = "No favorite added";
    ui::pickRow([](int menu, int index) { add(menu, index); }, t);
    ui::pop();  // back to the main menu, to go and find the row
}
}  // namespace

void load() {
    util::Ini ini;
    ini.load(path());
    g_favs.clear();
    for (const auto& kv : ini.kv) {
        if (kv.first.rfind(kPrefix, 0) != 0) continue;
        const std::vector<std::string> f = util::split(kv.second, '|');
        if (f.size() < 2 || g_favs.size() >= kMax) continue;
        Fav v{util::trim(f[0]), util::trim(f[1]), f.size() > 2 ? util::trim(f[2]) : util::trim(f[0])};
        if (!v.page.empty() && !v.row.empty()) g_favs.push_back(v);
    }
    if (!g_favs.empty()) util::log("favorites: %zu loaded", g_favs.size());
}

size_t count() { return g_favs.size(); }

int buildMenu() {
    g_menu = ui::create("Favorites", "favorites");
    g_editMenu = ui::create("Edit Favorites", "edit_favorites");
    ui::get(g_menu).remember = ui::get(g_editMenu).remember = false;  // their own pages remember them
    ui::get(g_menu).newIn = "1.1.0";

    ui::get(g_menu).rebuild = [](ui::Menu& m) {
        std::vector<ui::Item> rows;  // found first: looking for a row can build other pages
        for (const Fav& f : g_favs) {
            const std::pair<int, int> at = keybinds::findRow(f.page, f.row);
            ui::Item it;
            if (at.first >= 0 && at.first != g_menu) {
                it = ui::get(at.first).items[size_t(at.second)];
                it.desc = i18n::tr(f.title) + ": " + it.desc;
                it.newIn = nullptr;
            } else {
                it.type = ui::Type::Info;
                it.label = i18n::tr(f.row);
                it.key = f.row;
                it.desc = i18n::tr("This row isn't in the menu now (a removed saved place, or an addon that's off). Edit Favorites takes it out.");
                it.value = [] { return i18n::tr("not found"); };
            }
            rows.push_back(std::move(it));
        }
        for (ui::Item& it : rows) m.items.push_back(std::move(it));
        m.action("Add a Favorite...", "Press this, go to any row of the menu and press Enter: it's on this page from then on, working as "
                 "it does on its own page. On a link, Right adds the page it opens.", [] { startAdd(); })
            .val([] { return ui::pickingRow() ? i18n::tr("Pick a row...") : std::string(); });
        if (!g_favs.empty()) m.link("Edit Favorites", g_editMenu, "Take rows off this page, or change their order.");
    };

    ui::get(g_editMenu).rebuild = [](ui::Menu& m) {
        if (g_favs.empty()) m.info("No favorites yet", "Add a Favorite is on the page before this one.");
        for (size_t i = 0; i < g_favs.size(); ++i) {
            const std::string page = i18n::tr(g_favs[i].title);
            m.action(g_favs[i].row, "Enter takes it off Favorites (its own page keeps it). Right moves it up.", [i] {
                 if (i >= g_favs.size()) return;
                 const std::string name = i18n::tr(g_favs[i].row);
                 g_favs.erase(g_favs.begin() + std::ptrdiff_t(i));
                 save();
                 util::notify("%s removed from Favorites", name.c_str());
                 ui::refresh();
             })
                .val([page] { return page; })
                .right([i] {
                    if (i == 0 || i >= g_favs.size()) return;
                    std::swap(g_favs[i], g_favs[i - 1]);
                    save();
                    ui::refresh();
                }, "Move Up");
        }
    };
    return g_menu;
}
}  // namespace favorites
