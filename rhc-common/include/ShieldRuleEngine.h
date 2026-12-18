#pragma once
#include <string>
#include <vector>
#include <map>
#include "DatabaseManager.h"

namespace RHC {
    enum class ShieldAction {
        ALLOW,
        BLOCK_CONTENT,
        BLOCK_APP
    };

    struct ShieldResult {
        ShieldAction action;
        std::string reason;
    };

    // The word lists and rules mirror the Android ShieldRuleEngine.kt, so a page scores the same
    // on the phone and the computer. Change both together.
    class ShieldRuleEngine {
    private:
        std::vector<std::string> hardWords = {
            "nsfw", "porno", "porn", "pornography", "pornstar", "hentai", "milf", "xnxx", "xvideo", "xvideos",
            "pornhub", "onlyfans", "redtube", "brazzers", "xhamster", "rule34", "orgasm", "orgasms", "horny",
            "masturbate", "masturbation", "chaturbate", "fap", "fapping", "jerkoff", "jerk off", "blowjob", "blowjobs",
            "cumshot", "cumshots", "creampie", "deepthroat", "gangbang", "cunnilingus", "fellatio", "ejaculation",
            "vagina", "clitoris", "penis", "erotica", "escort service", "escort services", "escort agency", "escort agencies", "escort girl", "escort girls", "striptease", "stripclub", "playboy", "beeg",
            "spankbang", "eporner", "bdsmd", "色情", "黄片"
        };
        std::vector<std::string> softWords = {
            "explicit", "sensitive content", "fuck", "fucking", "bitch", "nude", "naked", "sex", "erotic",
            "cleavage", "lingerie", "bikini", "breast", "breasts", "boobs", "tits", "ass", "butt", "booty",
            "intimacy", "intimate", "adult", "mature", "romance", "dildo", "underwear", "strip", "sensual",
            // Not a hard word: games have escort missions, police escort convoys, Ford made the Escort.
            // The escort-service sense is caught by the phrases in the hard words
            "escort"
        };
        // Soft words that count every time they appear; every other soft word counts once however
        // often it appears, so a chat or a script that swears a lot doesn't add up to a block
        std::vector<std::string> strongSoftWords = {"nude", "naked", "boobs", "tits", "sex"};
        // These only count as whole words ("sex" isn't in "Sussex", "ass" isn't in "class")
        std::vector<std::string> wholeWordRequired = {"ass", "butt", "strip", "sex", "tits", "fap", "milf", "anal", "breast", "breasts",
                                                      "mature", "nude", "naked", "dick", "cock", "pussy", "cum", "adult"};
        // Wiped before matching
        std::vector<std::string> safePhrases = {
            "chicken breast", "turkey breast", "duck breast", "breast fillet", "breast meat", "breast cancer", "breastfeeding", "breast feeding", "breaststroke", "breast stroke",
            "weather stripping", "power strip", "comic strip", "strip mall", "sex education", "fair sex",
            "1 adult", "2 adults", "adult ticket", "adult tickets", "adult price", "adult fare", "adult education", "adult learning", "young adult", "adult size"
        };
        // A word with one of its safe words within 40 characters doesn't count
        std::vector<std::string> breastContext = {
            "chicken", "turkey", "duck", "poultry", "cancer", "feed", "pump", "milk", "meat", "recipe", "roast", "fried", "grill", "bake", "oven",
            "bone", "fillet", "skin", "kg", "per kg", "price", "cook", "marinade", "stuffed", "protein", "calorie", "serving", "dice", "slice",
            "screening", "mammogram", "stroke", "swim", "nursing", "baby", "countdown", "woolworths", "new world", "pak'n", "butcher"
        };
        std::map<std::string, std::vector<std::string>> safeContext = {
            {"breast", breastContext},
            {"breasts", breastContext},
            {"adult", {"ticket", "child", "children", "kid", "senior", "concession", "student", "family", "infant", "teen", "youth",
                       "price", "fare", "admission", "entry", "book", "booking", "pass", "per person", "guest", "passenger", "seat",
                       "qty", "quantity", "select", "add", "$", "nz$", "education", "learning", "literacy", "dental", "vaccine", "dose",
                       "size", "fiction", "young", "member", "pool", "swim", "bus", "ferry", "flight", "cinema", "movie", "event"}},
            {"mature", {"cheese", "cheddar", "tree", "forest", "nature", "audience", "rating", "market", "economy", "student", "age"}},
            {"strip", {"weather", "power", "comic", "mall", "led", "light", "bacon", "steak", "pork", "beef", "wood", "metal", "plastic", "stripes"}},
            {"naked", {"eye", "truth", "mole rat", "gun", "snake", "bike", "motorcycle", "short", "option"}},
            {"nude", {"lipstick", "makeup", "color", "colour", "shoe", "heels", "palette", "nails", "painting", "art", "museum"}},
        };
        // Sites the content guard leaves alone (coding this app means reading these word lists)
        std::vector<std::string> safeDomains = {"github", "codespaces", "aistudio"};
        // Sites always allowed, by host and its subdomains: the user's own website and Gab
        // (permanentSafeSites on Android)
        std::vector<std::string> permanentSafeSites = {"hightestosteronechristianity.com", "gab.com"};
        // Apps it leaves alone, by window title, for windows with no address bar
        std::vector<std::string> safeTitles = {"github", "codespaces", "aistudio", "lcode", "visual studio code", "high testosterone christianity", "gab social"};
        // Words that block a browser address or search outright
        std::vector<std::string> explicitAddressWords = {"sexy", "porn", "nude", "naked", "nsfw", "porno", "onlyfans", "xvideo", "pornhub", "rule34", "erotic"};

        bool isMatchValid(const std::string& word, size_t index, const std::string& text) const;

    public:
        // `site` is the host in the window's address bar ("" when it has none) and `windowTitle`
        // its title: they decide whether the window is a safe one, never words elsewhere on the page
        ShieldResult evaluateScreenText(const std::string& rawText, DatabaseManager& db,
                                        const std::string& site = "", const std::string& windowTitle = "");

        // Whether what's in a browser's address bar (an address or a search being typed) is explicit
        bool isExplicitAddress(const std::string& addressBarText) const;

        // The host of what a browser's address bar holds ("https://m.youtube.com/watch?v=1" ->
        // "m.youtube.com"), or "" when it is a search being typed rather than an address
        static std::string hostOf(const std::string& addressBarText);
        // Whether a page on `host` falls under a blocklist entry: the site itself or any of its
        // subdomains ("youtube.com" covers "m.youtube.com" but not "notyoutube.com"). An entry
        // with no dot ("youtube") matches that name anywhere in the host.
        static bool hostMatchesDomain(const std::string& host, const std::string& blockedDomain);
    };
}
