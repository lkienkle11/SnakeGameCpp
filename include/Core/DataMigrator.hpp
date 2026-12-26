#pragma once

#include <string>

namespace snake {

struct MigrationSummary {
    int previousSchemaVersion = 0;
    int currentSchemaVersion = 3;
    bool migratedSettings = false;
    bool migratedScores1P = false;
    bool migratedOnlineHistory = false;
    bool migratedSession1P = false;
};

class DataMigrator {
public:
    static constexpr int kCurrentSchemaVersion = 3;

    // Safely migrates existing user data files in `dataDir` without deleting old user data.
    static MigrationSummary migrateAll(const std::string& dataDir);
};

} // namespace snake
