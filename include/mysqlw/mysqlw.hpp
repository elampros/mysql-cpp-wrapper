// mysqlw/mysqlw.hpp - the whole public interface in one include.
//
// Including the individual headers is cheaper; this one is for when you would
// rather not think about which.
#ifndef MYSQLW_MYSQLW_HPP
#define MYSQLW_MYSQLW_HPP

#include "mysqlw/ColumnInfo.hpp"
#include "mysqlw/Connection.hpp"
#include "mysqlw/ConnectionConfig.hpp"
#include "mysqlw/ConnectionPool.hpp"
#include "mysqlw/Error.hpp"
#include "mysqlw/Library.hpp"
#include "mysqlw/Nullable.hpp"
#include "mysqlw/ResultSet.hpp"
#include "mysqlw/Row.hpp"
#include "mysqlw/Statement.hpp"
#include "mysqlw/Transaction.hpp"
#include "mysqlw/Types.hpp"
#include "mysqlw/Value.hpp"

#endif // MYSQLW_MYSQLW_HPP
