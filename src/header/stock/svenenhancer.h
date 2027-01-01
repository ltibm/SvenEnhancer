#pragma once
#include <string>
#include <regex>
#include <fstream>
#include <iostream>
#include <ctime>
#include <unordered_map>
#include <unordered_set>
#include <bitset>
#include <algorithm>
#include <thread>
#ifdef _MSC_VER
#include <cstdio>
namespace std {
    using ::_snprintf;
}
#endif

#include "json.hpp"
#include <toml.hpp>

#include <extdll.h>	
#include <meta_api.h>
#include <cstddef>
#include <casmodule.h>
#include <entity_state.h>
#include <usercmd.h>
#include "signatures.h"
#include "angelscript_addon.h"
#include "asext_api.h"
#include "tempstring.h"
#include "constants.h"
#include "casbasegcobject.h"
#include "sefunction.h"
#include "sven_enhancer_as.h"
#include "globaltypes.h"
#include "utilities.h"

#include "extern_hook.h"
#include "angelscript_helper.h"
#include <ghooks.h>
#include <jvalue.h>
#include <tvalue.h>
#include <moduledata.h>
#include <callbackmethod.h>
#include <curlfn.h>
#include <rest.h>