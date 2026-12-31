#pragma once

#include "core.hpp"
#include "models.hpp"

namespace geo {

DatabaseHealth inspectDatabaseHealth(DB& db);
bool columnExists(DB& db, const S& table, const S& column);
bool tableExists(DB& db, const S& table);

} // namespace geo
