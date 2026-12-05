#include "UIAScanner.h"
#include <windows.h>
#include <uiautomation.h>
#include <cwctype>
#include "include/ShieldRuleEngine.h"

// Older mingw-w64 headers lack some of these ids
#ifndef UIA_EditControlTypeId
#define UIA_EditControlTypeId 50004
#endif
#ifndef UIA_ValueValuePropertyId
#define UIA_ValueValuePropertyId 30045
#endif
#ifndef UIA_AutomationIdPropertyId
#define UIA_AutomationIdPropertyId 30011
#endif
#ifndef UIA_ControlTypePropertyId
#define UIA_ControlTypePropertyId 30003
#endif
#ifndef UIA_HasKeyboardFocusPropertyId
#define UIA_HasKeyboardFocusPropertyId 30008
#endif

namespace RHC {
    namespace UIAScanner {
        static std::string ToUtf8(const wchar_t* s, int len) {
            if (!s || len <= 0) return "";
            int size = WideCharToMultiByte(CP_UTF8, 0, s, len, NULL, 0, NULL, NULL);
            std::string out(size, 0);
            WideCharToMultiByte(CP_UTF8, 0, s, len, &out[0], size, NULL, NULL);
            return out;
        }

        static std::wstring Lower(std::wstring s) {
            for (auto& c : s) c = towlower(c);
            return s;
        }

        // The address bar is an edit box that browsers name or id after an address: Chrome, Edge
        // and Brave "Address and search bar", Opera "Address field", Firefox "Search with Google
        // or enter address" (id "urlbar-input" in any language), logOS's browser id "address".
        static bool IsAddressBar(const std::wstring& name, const std::wstring& automationId) {
            std::wstring n = Lower(name), id = Lower(automationId);
            return id == L"urlbar-input" || id.find(L"address") != std::wstring::npos ||
                   n.find(L"address") != std::wstring::npos || n.find(L"adresse") != std::wstring::npos ||
                   n.find(L"adressleiste") != std::wstring::npos;
        }

        Scan ScanWindow(HWND hwnd) {
            Scan scan;
            if (!hwnd) return scan;

            wchar_t title[1024] = {0};
            int titleLen = GetWindowTextW(hwnd, title, 1024);
            scan.text = ToUtf8(title, titleLen) + " ";

            // FIX: Instantiate COM Object ONCE and keep it alive in memory.
            // Drops CPU usage significantly and stops COM memory leak.
            static IUIAutomation* pAutomation = NULL;
            if (pAutomation == NULL) {
                HRESULT hr = CoCreateInstance(__uuidof(CUIAutomation), NULL, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), (void**)&pAutomation);
                if (FAILED(hr)) { pAutomation = NULL; return scan; } // Fallback to just scanning window title
            }

            // One cross-process request that brings back every element's name (and, for the
            // address bar, its type, id and text) instead of a call into the app per element.
            // Mode None: just the cached values, not live elements
            static IUIAutomationCacheRequest* pCache = NULL;
            if (pCache == NULL && SUCCEEDED(pAutomation->CreateCacheRequest(&pCache))) {
                pCache->AddProperty(UIA_NamePropertyId);
                pCache->AddProperty(UIA_ControlTypePropertyId);
                pCache->AddProperty(UIA_AutomationIdPropertyId);
                pCache->AddProperty(UIA_ValueValuePropertyId);
                pCache->AddProperty(UIA_HasKeyboardFocusPropertyId);
                pCache->put_AutomationElementMode(AutomationElementMode_None);
            }
            if (!pCache) return scan;

            IUIAutomationElement* pWindow = NULL;
            if (FAILED(pAutomation->ElementFromHandle(hwnd, &pWindow)) || !pWindow) return scan;

            IUIAutomationCondition* pCondition = NULL;
            pAutomation->CreateTrueCondition(&pCondition);
            IUIAutomationElementArray* pArray = NULL;
            if (pCondition) pWindow->FindAllBuildCache(TreeScope_Descendants, pCondition, pCache, &pArray);

            if (pArray != NULL) {
                int count = 0; pArray->get_Length(&count);
                for (int i = 0; i < count; i++) {
                    IUIAutomationElement* pChild = NULL;
                    if (FAILED(pArray->GetElement(i, &pChild)) || !pChild) continue;

                    BSTR name = NULL;
                    std::wstring wname;
                    if (SUCCEEDED(pChild->get_CachedName(&name)) && name != NULL) {
                        wname.assign(name, SysStringLen(name));
                        scan.text += ToUtf8(name, SysStringLen(name)) + " ";
                        SysFreeString(name);
                    }

                    int type = 0;
                    if ((scan.url.empty() || scan.addressText.empty()) && SUCCEEDED(pChild->get_CachedControlType(&type)) && type == UIA_EditControlTypeId) {
                        BSTR id = NULL;
                        std::wstring wid;
                        if (SUCCEEDED(pChild->get_CachedAutomationId(&id)) && id != NULL) { wid.assign(id, SysStringLen(id)); SysFreeString(id); }
                        if (IsAddressBar(wname, wid)) {
                            VARIANT v; VariantInit(&v);
                            // Only an address counts as the url: a form's "Address" box on the page holds a street
                            if (SUCCEEDED(pChild->GetCachedPropertyValue(UIA_ValueValuePropertyId, &v)) && v.vt == VT_BSTR && v.bstrVal) {
                                std::string value = ToUtf8(v.bstrVal, SysStringLen(v.bstrVal));
                                if (scan.addressText.empty()) {
                                    scan.addressText = value;
                                    BOOL focused = FALSE;
                                    scan.addressFocused = SUCCEEDED(pChild->get_CachedHasKeyboardFocus(&focused)) && focused;
                                }
                                if (scan.url.empty() && !RHC::ShieldRuleEngine::hostOf(value).empty()) scan.url = value;
                            }
                            VariantClear(&v);
                        }
                    }
                    pChild->Release();
                }
                pArray->Release();
            }
            if (pCondition) pCondition->Release();
            pWindow->Release();
            return scan;
        }
    }
}
