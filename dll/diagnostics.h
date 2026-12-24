#pragma once

#include <string>

namespace Diagnostics
{
	void setLogPath( const char* path );
	void logLine( const char* format, ... );
	void logLineOnce( const char* tag, const char* format, ... );
	void addEvent( const char* format, ... );
#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
	std::string eventsJson();
#endif
}
