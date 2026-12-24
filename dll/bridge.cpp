#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>

#include <process.h>
#include <cstdio>
#include <cstring>
#include <string>

#include "bridge.h"
#include "diagnostics.h"

#pragma comment( lib, "ws2_32.lib" )

namespace
{
	Bridge::Context g_context = {};
	std::string urlDecode( const std::string& text )
	{
		std::string result;
		result.reserve( text.size() );
		for ( size_t i = 0; i < text.size(); ++i )
		{
			if ( text[ i ] == '%' && i + 2 < text.size() )
			{
				char szHex[ 3 ] = { text[ i + 1 ], text[ i + 2 ], '\0' };
				result.push_back( static_cast< char >( strtol( szHex, nullptr, 16 ) ) );
				i += 2;
			}
			else if ( text[ i ] == '+' )
			{
				result.push_back( ' ' );
			}
			else
			{
				result.push_back( text[ i ] );
			}
		}
		return result;
	}

	std::string queryValue( const std::string& query, const char* pszKey )
	{
		const size_t keyLength = strlen( pszKey );
		size_t pos = 0;
		while ( pos < query.size() )
		{
			size_t end = query.find( '&', pos );
			if ( end == std::string::npos )
				end = query.size();
			const std::string pair = query.substr( pos, end - pos );
			const size_t equals = pair.find( '=' );
			const std::string key = equals == std::string::npos ? pair : pair.substr( 0, equals );
			if ( key.size() == keyLength && _strnicmp( key.c_str(), pszKey, keyLength ) == 0 )
				return urlDecode( equals == std::string::npos ? "" : pair.substr( equals + 1 ) );
			pos = end + 1;
		}
		return "";
	}

	void sendAll( SOCKET client, const char* pszData, size_t length )
	{
		size_t sent = 0;
		while ( sent < length )
		{
			const int chunk = send( client, pszData + sent, static_cast< int >( length - sent ), 0 );
			if ( chunk <= 0 )
				return;
			sent += static_cast< size_t >( chunk );
		}
	}

	std::string route( const std::string& path, const std::string& query )
	{
		if ( !g_context.status )
			return "{\"error\":\"bridge not initialised\"}";

		if ( path == "/status" || path == "/" )
			return g_context.status();

		if ( path == "/events" )
			return Diagnostics::eventsJson();

		if ( path == "/achievements" )
			return g_context.achievements ? g_context.achievements() : "{\"error\":\"no achievements handler\"}";

		if ( path == "/log" )
		{
			int lines = atoi( queryValue( query, "lines" ).c_str() );
			if ( lines <= 0 )
				lines = 40;
			return g_context.log ? g_context.log( lines ) : "{\"error\":\"no log handler\"}";
		}


		return "{\"error\":\"unknown endpoint\"}";
	}

	void handleClient( SOCKET client )
	{
		char szRequest[ 8192 ] = {};
		const int received = recv( client, szRequest, sizeof( szRequest ) - 1, 0 );
		if ( received <= 0 )
			return;

		std::string request( szRequest, static_cast< size_t >( received ) );
		const size_t lineEnd = request.find( "\r\n" );
		const std::string requestLine = lineEnd == std::string::npos ? request : request.substr( 0, lineEnd );

		const size_t firstSpace = requestLine.find( ' ' );
		const size_t secondSpace = firstSpace == std::string::npos ? std::string::npos : requestLine.find( ' ', firstSpace + 1 );
		if ( firstSpace == std::string::npos || secondSpace == std::string::npos )
			return;

		std::string target = requestLine.substr( firstSpace + 1, secondSpace - firstSpace - 1 );
		std::string query;
		const size_t questionMark = target.find( '?' );
		if ( questionMark != std::string::npos )
		{
			query = target.substr( questionMark + 1 );
			target = target.substr( 0, questionMark );
		}

		Diagnostics::logLine( "GET %s%s%s", target.c_str(), query.empty() ? "" : "?", query.c_str() );

		const std::string body = route( target, query );
		std::string response = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\n";
		response += "Content-Length: " + std::to_string( body.size() ) + "\r\nConnection: close\r\n\r\n";
		response += body;

		sendAll( client, response.data(), response.size() );
	}

	unsigned __stdcall serve( void* portValue )
	{
		const auto port = static_cast< unsigned short >( reinterpret_cast< uintptr_t >( portValue ) );
		WSADATA wsaData;
		if ( WSAStartup( MAKEWORD( 2, 2 ), &wsaData ) != 0 )
		{
			Diagnostics::logLine( "bridge: WSAStartup failed" );
			return 1;
		}

		const SOCKET server = socket( AF_INET, SOCK_STREAM, IPPROTO_TCP );
		if ( server == INVALID_SOCKET )
		{
			Diagnostics::logLine( "bridge: socket failed, error %d", WSAGetLastError() );
			WSACleanup();
			return 1;
		}

		sockaddr_in address = {};
		address.sin_family = AF_INET;
		address.sin_port = htons( port );
		address.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
		if ( bind( server, reinterpret_cast< sockaddr* >( &address ), sizeof( address ) ) != 0
			|| listen( server, 8 ) != 0 )
		{
			Diagnostics::logLine( "bridge: listen on 127.0.0.1:%u failed, error %d", port, WSAGetLastError() );
			closesocket( server );
			WSACleanup();
			return 1;
		}

		Diagnostics::logLine( "bridge: listening on http://127.0.0.1:%u/", port );
		for ( SOCKET client; (client = accept( server, nullptr, nullptr )) != INVALID_SOCKET; )
		{
			const DWORD timeoutMs = 1000;
			setsockopt( client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast< const char* >( &timeoutMs ), sizeof( timeoutMs ) );
			setsockopt( client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast< const char* >( &timeoutMs ), sizeof( timeoutMs ) );
			handleClient( client );
			closesocket( client );
		}

		closesocket( server );
		WSACleanup();
		return 0;
	}
}

namespace Bridge
{
	bool start( unsigned short port, const Context& context )
	{
		g_context = context;
		// The loader calls us during process attach. Initialise Winsock on the worker.
		const uintptr_t worker = _beginthreadex( nullptr, 0, serve, reinterpret_cast< void* >( static_cast< uintptr_t >( port ) ), 0, nullptr );
		if ( !worker )
		{
			Diagnostics::logLine( "bridge: could not start the diagnostics worker" );
			return false;
		}
		CloseHandle( reinterpret_cast< HANDLE >( worker ) );
		return true;
	}

	std::string jsonEscape( const std::string& text )
	{
		std::string result;
		result.reserve( text.size() + 8 );
		for ( char ch : text )
		{
			switch ( ch )
			{
				case '"':  result += "\\\""; break;
				case '\\': result += "\\\\"; break;
				case '\n': result += "\\n"; break;
				case '\r': result += "\\r"; break;
				case '\t': result += "\\t"; break;
				default:
					if ( static_cast< unsigned char >( ch ) < 0x20 )
					{
						char szBuffer[ 8 ];
						snprintf( szBuffer, sizeof( szBuffer ), "\\u%04x", ch );
						result += szBuffer;
					}
					else
					{
						result += ch;
					}
					break;
			}
		}
		return result;
	}
}
