#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace Bridge
{
	struct Context
	{
		std::string ( *status )( );
		std::string ( *log )( int lines );
		std::string ( *achievements )( );
	};

	bool start( unsigned short port, const Context& context );
	std::string jsonEscape( const std::string& text );
}
