#pragma once
// The app has one SaveSystem, and that has one game version for every file. Here each file has a version of its
// own, so it is put there for one read or write and taken away again. Else what was opened last would decide
// which of the others can still be read.
#include "save/SaveSystem.h"

namespace wl {

class SaveVersion {
public:
    SaveVersion(SaveSystem& saves, int newest, int oldest) : m_saves(saves), m_newest(saves.gameVersion()), m_oldest(saves.oldestLoadableVersion()) { saves.setGameVersion(newest, oldest); }
    ~SaveVersion() { m_saves.setGameVersion(m_newest, m_oldest); }
    SaveVersion(const SaveVersion&) = delete;
    SaveVersion& operator=(const SaveVersion&) = delete;

private:
    SaveSystem& m_saves;
    int m_newest, m_oldest;
};

} // namespace wl
