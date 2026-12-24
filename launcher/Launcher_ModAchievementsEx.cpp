#include <Windows.h>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <string>
#include "resource.h"

namespace
{
	constexpr wchar_t vanillaLauncher[] = L"SamSM_ModAchievementsEx.exe";
	constexpr wchar_t moddableLauncher[] = L"SamSM_Unrestricted_ModAchievementsEx.exe";
	constexpr wchar_t vanillaGame[] = L"SamSM.exe";
	constexpr wchar_t moddableGame[] = L"SamSM_Unrestricted.exe";

	std::wstring quoteArgument( const std::wstring& argument )
	{
		std::wstring quoted = L"\"";
		size_t backslashes = 0;
		for ( wchar_t character : argument )
		{
			if ( character == L'\\' )
			{
				++backslashes;
				continue;
			}
			quoted.append( character == L'"' ? 2 * backslashes + 1 : backslashes, L'\\' );
			quoted += character;
			backslashes = 0;
		}
		quoted.append( 2 * backslashes, L'\\' );
		return quoted + L'"';
	}

	bool isFile( const std::filesystem::path& path )
	{
		const DWORD attributes = GetFileAttributesW( path.c_str() );
		return attributes != INVALID_FILE_ATTRIBUTES && ( attributes & FILE_ATTRIBUTE_DIRECTORY ) == 0;
	}

	bool extractLibrary( std::wstring& path )
	{
		HRSRC resource = FindResourceW( nullptr, MAKEINTRESOURCEW( IDR_DLL1 ), MAKEINTRESOURCEW( 10 ) );
		if ( !resource ) return false;
		DWORD length = SizeofResource( nullptr, resource );
		HGLOBAL loaded = LoadResource( nullptr, resource );
		const void* data = loaded ? LockResource( loaded ) : nullptr;
		if ( !data || !length ) return false;
		wchar_t tempDir[MAX_PATH], tempFile[MAX_PATH];
		DWORD n = GetTempPathW( MAX_PATH, tempDir );
		if ( !n || n >= MAX_PATH || !GetTempFileNameW( tempDir, L"sma", 0, tempFile ) ) return false;
		path = tempFile;
		HANDLE file = CreateFileW( tempFile, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_TEMPORARY, nullptr );
		if ( file == INVALID_HANDLE_VALUE ) { DeleteFileW( tempFile ); return false; }
		DWORD written = 0;
		bool ok = WriteFile( file, data, length, &written, nullptr ) && written == length;
		CloseHandle( file );
		if ( !ok ) DeleteFileW( tempFile );
		return ok;
	}
	bool load_dll( const PROCESS_INFORMATION& process, const std::wstring& dllPath )
	{
		const size_t pathBytes = ( dllPath.size() + 1 ) * sizeof( wchar_t );
		void* remotePath = VirtualAllocEx( process.hProcess, nullptr, pathBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
		return remotePath
			&& WriteProcessMemory( process.hProcess, remotePath, dllPath.c_str(), pathBytes, nullptr )
			&& QueueUserAPC( reinterpret_cast<PAPCFUNC>( LoadLibraryW ), process.hThread, reinterpret_cast<ULONG_PTR>( remotePath ) );
	}

	int showError( const wchar_t* message )
	{
		fwprintf( stderr, L"%ls\n", message );
		MessageBoxW( nullptr, message, L"Siberian Mayhem Mod Achievements", MB_OK | MB_ICONERROR );
		return 1;
	}
}

int wmain( int argc, wchar_t* argv[] )
{
	wchar_t launcherPath[32768];
	DWORD pathLength = GetModuleFileNameW( nullptr, launcherPath, ARRAYSIZE( launcherPath ) );
	if ( pathLength == 0 || pathLength >= ARRAYSIZE( launcherPath ) )
		return showError( L"Unable to determine the launcher's path." );

	const std::filesystem::path launcher( launcherPath );
	const std::filesystem::path directory = launcher.parent_path();
	const std::wstring name = launcher.filename().native();
	const wchar_t* gameName;
	if ( _wcsicmp( name.c_str(), vanillaLauncher ) == 0 )
		gameName = vanillaGame;
	else if ( _wcsicmp( name.c_str(), moddableLauncher ) == 0 )
		gameName = moddableGame;
	else
		return showError( L"Use one of the two supplied launcher filenames." );

	const auto game = directory / gameName;
	if ( !isFile( game ) )
		return showError( L"Place the launcher in the game's Bin\\x64 folder." );

	int firstArgument = 1;
	if ( argc > 1 )
	{
		const auto steamTarget = std::filesystem::path( argv[1] ).filename().native();
		if ( _wcsicmp( steamTarget.c_str(), vanillaGame ) == 0 || _wcsicmp( steamTarget.c_str(), moddableGame ) == 0 )
			++firstArgument;
	}
	std::wstring commandLine = quoteArgument( game.native() );
	for ( int i = firstArgument; i < argc; ++i )
	{
		commandLine += L' ';
		commandLine += quoteArgument( argv[i] );
	}
	if ( commandLine.size() >= 32767 )
		return showError( L"The game launch command is too long." );
	std::wstring library;
	if ( !extractLibrary( library ) ) return showError( L"Unable to unpack the embedded mod library." );

	STARTUPINFOW startup = {};
	startup.cb = sizeof( startup );
	PROCESS_INFORMATION process = {};
	if ( !CreateProcessW( game.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
		CREATE_SUSPENDED | DETACHED_PROCESS, nullptr, directory.c_str(), &startup, &process ) )
	{ DeleteFileW( library.c_str() ); return showError( L"Unable to start the game executable." ); }

	const bool started = load_dll( process, library ) && ResumeThread( process.hThread ) != DWORD( -1 );
	if ( !started )
		TerminateProcess( process.hProcess, 1 );
	WaitForSingleObject( process.hProcess, INFINITE );
	DeleteFileW( library.c_str() );
	CloseHandle( process.hThread );
	CloseHandle( process.hProcess );
	return started ? 0 : showError( L"Unable to load ModAchievementsEx.dll." );
}
