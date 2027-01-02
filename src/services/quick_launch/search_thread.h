#pragma once

#include <functional>

// The thread for all quick launch providers, so that they can't block the GUI. It runs until YASB exits.
class QThread;
QThread *searchThread();

// Runs work on the search thread. All tasks run in order.
void onSearchThread(std::function<void()> work);
