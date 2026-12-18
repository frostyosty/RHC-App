#include <ctime>
#include <cstdio>
#include <algorithm>
#include <set>
#include <cctype>
#include "../include/ShieldRuleEngine.h"
#include "../include/StringUtils.h"

namespace RHC {
    // A letter or digit for word boundaries. Bytes of a multi-byte UTF-8 character count as
    // letters, so "sex" inside a non-English word isn't a whole word either.
    static bool isWordChar(char c) {
        unsigned char u = static_cast<unsigned char>(c);
        return u >= 0x80 || std::isalnum(u);
    }

    bool ShieldRuleEngine::isMatchValid(const std::string& word, size_t index, const std::string& text) const {
        if (std::find(wholeWordRequired.begin(), wholeWordRequired.end(), word) != wholeWordRequired.end()) {
            bool startOk = index == 0 || !isWordChar(text[index - 1]);
            size_t end = index + word.length();
            bool endOk = end >= text.length() || !isWordChar(text[end]);
            if (!startOk || !endOk) return false;
        }
        auto ctx = safeContext.find(word);
        if (ctx != safeContext.end()) {
            size_t from = index > 40 ? index - 40 : 0;
            std::string window = text.substr(from, std::min(text.length(), index + word.length() + 40) - from);
            for (const auto& safe : ctx->second) {
                if (window.find(safe) != std::string::npos) return false;
            }
        }
        return true;
    }

    bool ShieldRuleEngine::isExplicitAddress(const std::string& addressBarText) const {
        std::string a = StringUtils::toLower(addressBarText);
        if (a.empty()) return false;
        for (const auto& w : explicitAddressWords) if (a.find(w) != std::string::npos) return true;
        // "sex" only on its own ("sussex.ac.uk" is fine), split on anything not a letter or digit
        std::string token;
        for (size_t i = 0; i <= a.size(); i++) {
            unsigned char c = i < a.size() ? static_cast<unsigned char>(a[i]) : ' ';
            if (c < 0x80 && std::isalnum(c)) { token += (char)c; continue; }
            if (token == "sex") return true;
            token.clear();
        }
        return false;
    }

    ShieldResult ShieldRuleEngine::evaluateScreenText(const std::string& rawText, DatabaseManager& db,
                                                      const std::string& site, const std::string& windowTitle) {
        // FIX: Removed C++ Nightfall Red Wall trigger entirely.
        // Desktop now relies exclusively on the Dimming/Flashlight Overlay in Guardian.cpp.

        // Safe by where you are, not by a word on screen: "GitHub" in a bookmark, a tab title
        // or a footer used to switch the guard off for the whole browser
        if (!site.empty()) {
            std::string s = StringUtils::toLower(site);
            for (const auto& domain : safeDomains) if (s.find(domain) != std::string::npos) return {ShieldAction::ALLOW, ""};
            for (const auto& domain : permanentSafeSites) if (hostMatchesDomain(s, domain)) return {ShieldAction::ALLOW, ""};
        } else {
            std::string t = StringUtils::toLower(windowTitle);
            for (const auto& name : safeTitles) if (t.find(name) != std::string::npos) return {ShieldAction::ALLOW, ""};
        }

        std::string text = StringUtils::toLower(rawText);

        for (const auto& phrase : safePhrases) {
            size_t pos;
            while ((pos = text.find(phrase)) != std::string::npos) text.replace(pos, phrase.length(), "***");
        }

        for (const auto& word : hardWords) {
            for (size_t pos = text.find(word); pos != std::string::npos; pos = text.find(word, pos + word.length())) {
                if (isMatchValid(word, pos, text)) return {ShieldAction::BLOCK_CONTENT, "Content Guard: " + word};
            }
        }

        // Longer pages brush past mild words by sheer volume, so the bar rises with length:
        // +1 per 3000 characters past the first 2000, at most +4 (as on Android)
        int lengthBonus = std::min(4, std::max(0, (int)text.length() - 2000) / 3000);
        int threshold = 4 + lengthBonus;

        int hits = 0, strongHits = 0;
        std::vector<std::string> caught;
        std::set<std::string> otherDistinct;
        for (const auto& word : softWords) {
            bool strong = std::find(strongSoftWords.begin(), strongSoftWords.end(), word) != strongSoftWords.end();
            for (size_t pos = text.find(word); pos != std::string::npos; pos = text.find(word, pos + word.length())) {
                if (!isMatchValid(word, pos, text)) continue;
                hits++;
                if (strong) strongHits++; else otherDistinct.insert(word);
                if (std::find(caught.begin(), caught.end(), word) == caught.end()) caught.push_back(word);
            }
        }
        int score = strongHits + (int)otherDistinct.size();
        if (score >= threshold) {
            std::string words;
            for (const auto& w : caught) words += (words.empty() ? "" : " & ") + w;
            return {ShieldAction::BLOCK_CONTENT, "Content Guard: " + words + " (detected " + std::to_string(hits) + " times)"};
        }

        return {ShieldAction::ALLOW, ""};
    }

    std::string ShieldRuleEngine::hostOf(const std::string& addressBarText) {
        std::string v = StringUtils::toLower(addressBarText);
        size_t first = v.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        v = v.substr(first, v.find_last_not_of(" \t\r\n") - first + 1);
        if (v.find(' ') != std::string::npos) return ""; // a search, not an address

        size_t scheme = v.find("://");
        if (scheme != std::string::npos) v = v.substr(scheme + 3);
        v = v.substr(0, v.find_first_of("/?#"));
        size_t at = v.find('@');
        if (at != std::string::npos) v = v.substr(at + 1);
        v = v.substr(0, v.find(':'));
        while (!v.empty() && v.back() == '.') v.pop_back();

        if (v.find('.') == std::string::npos || v.front() == '.') return "";
        for (char c : v) {
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || static_cast<unsigned char>(c) >= 0x80)) return "";
        }
        return v;
    }

    bool ShieldRuleEngine::hostMatchesDomain(const std::string& host, const std::string& blockedDomain) {
        if (host.empty()) return false;
        // The entry as typed may carry a scheme, www. or a path: keep only its host
        std::string d = hostOf(blockedDomain);
        if (d.empty()) {
            // No dot: a bare name like "youtube" matches it as a whole label of the host
            d = StringUtils::toLower(blockedDomain);
            d.erase(std::remove(d.begin(), d.end(), ' '), d.end());
            if (d.empty()) return false;
            for (const auto& label : StringUtils::split(host, '.')) if (label == d) return true;
            return false;
        }
        if (d.rfind("www.", 0) == 0) d = d.substr(4);
        if (host == d) return true;
        return host.length() > d.length() && host.compare(host.length() - d.length(), d.length(), d) == 0 &&
               host[host.length() - d.length() - 1] == '.';
    }
}
