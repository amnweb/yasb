#pragma once

#include "services/quick_launch/provider.h"

// The factory functions of all providers. Each one is defined in the file of the provider.

Provider *makeApps(const ProviderSettings &settings);
Provider *makeBinance(const ProviderSettings &settings);
Provider *makeBookmarks(const ProviderSettings &settings);
Provider *makeCalculator(const ProviderSettings &settings);
Provider *makeClipboardHistory(const ProviderSettings &settings);
Provider *makeColor(const ProviderSettings &settings);
Provider *makeCurrency(const ProviderSettings &settings);
Provider *makeDevTools(const ProviderSettings &settings);
Provider *makeEmoji(const ProviderSettings &settings);
Provider *makeFileSearch(const ProviderSettings &settings);
Provider *makeGithubNotifications(const ProviderSettings &settings);
Provider *makeHackerNews(const ProviderSettings &settings);
Provider *makeIpInfo(const ProviderSettings &settings);
Provider *makeKillProcess(const ProviderSettings &settings);
Provider *makePortViewer(const ProviderSettings &settings);
Provider *makeSettings(const ProviderSettings &settings);
Provider *makeSnippets(const ProviderSettings &settings);
Provider *makeSsh(const ProviderSettings &settings);
Provider *makeSystemCommands(const ProviderSettings &settings);
Provider *makeUnitConverter(const ProviderSettings &settings);
Provider *makeVscode(const ProviderSettings &settings);
Provider *makeWebSearch(const ProviderSettings &settings);
Provider *makeWindowSwitcher(const ProviderSettings &settings);
Provider *makeWindowsTerminal(const ProviderSettings &settings);
Provider *makeWorldClock(const ProviderSettings &settings);
Provider *makeWsl(const ProviderSettings &settings);
