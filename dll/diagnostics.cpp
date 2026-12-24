#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <set>
#include "diagnostics.h"

#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
#include <deque>
#include "bridge.h"
#endif

namespace
{
	char logPath[MAX_PATH] = {};
	std::mutex logMutex;
	std::set<std::string> seenTags;
#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
	std::deque<std::string> events;
#endif

	void writeLine( const char* text )
	{
		if ( !logPath[0] )
			return;

		FILE* file = nullptr;
		if ( fopen_s( &file, logPath, "a" ) != 0 )
			return;

		SYSTEMTIME now;
		GetLocalTime( &now );
		fprintf( file, "[%02u:%02u:%02u.%03u] %s\n",
			now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, text );
		fclose( file );
	}
}

void Diagnostics::setLogPath( const char* path )
{
	strncpy_s( logPath, path, _TRUNCATE );
}

void Diagnostics::logLine( const char* format, ... )
{
	char text[2048];
	va_list args;
	va_start( args, format );
	vsnprintf( text, sizeof( text ), format, args );
	va_end( args );
	std::lock_guard lock( logMutex );
	writeLine( text );
}

void Diagnostics::logLineOnce( const char* tag, const char* format, ... )
{
	std::lock_guard lock( logMutex );
	if ( !seenTags.emplace( tag ).second )
		return;

	char text[2048];
	va_list args;
	va_start( args, format );
	vsnprintf( text, sizeof( text ), format, args );
	va_end( args );
	writeLine( text );
}

void Diagnostics::addEvent( const char* format, ... )
{
	char text[2048];
	va_list args;
	va_start( args, format );
	vsnprintf( text, sizeof( text ), format, args );
	va_end( args );
	std::lock_guard lock( logMutex );
#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
	if ( events.size() == 200 )
		events.pop_front();
	events.emplace_back( text );
#endif
	writeLine( text );
}

#ifdef MOD_ACHIEVEMENTS_DEBUG_BRIDGE
std::string Diagnostics::eventsJson()
{
	std::lock_guard lock( logMutex );
	std::string json = "{\"count\":" + std::to_string( events.size() ) + ",\"events\":[";
	bool first = true;
	for ( const std::string& event : events )
	{
		if ( !first )
			json += ',';
		first = false;
		json += "\"" + Bridge::jsonEscape( event ) + "\"";
	}
	return json + "]}";
}
#endif
