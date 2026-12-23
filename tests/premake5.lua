-- Standalone test workspace. Deliberately NOT included from the root
-- premake5.lua: that file is shared with upstream (edo9300/edopro) and every
-- line we add to it is a merge conflict waiting for the next rebase. A
-- separate workspace costs one extra command and nothing else.
--
--   premake5 --file=tests/premake5.lua gmake2
--   make -C tests/build config=release
--   ./bin/banlist_tests   -- targetdir is "../bin" relative to this script,
--                            i.e. <repo root>/bin, not tests/bin
--
-- What can be linked here is exactly what has no gframe dependency: the
-- verification module, the diff module, the vendored Ed25519, and the shared
-- hash fold. If a test ever needs irrlicht or curl to run, the thing it is
-- testing is in the wrong file.

workspace "banlist_tests"
	configurations { "Debug", "Release" }
	location "build"
	targetdir "../bin"

project "banlist_tests"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++17"
	warnings "Extra"
	-- ../ocgcore: only for network.h's transitive include of ocgapi.h
	-- (dllinterface.h -> ocgapi.h), pulled in solely for the FASE 34
	-- cancello-2 HostInfo layout guard (banlist_tests.cpp). Nothing here
	-- calls into ocgcore or links against it.
	includedirs { "../gframe", "../ocgcore" }
	files {
		"banlist_tests.cpp",
		"banlist_diff_tests.cpp",
		"title_tests.cpp",
		"update_tests.cpp",
		"game_data_ready_tests.cpp",
		"online_gate_tests.cpp",
		"updater_managed_files_tests.cpp",
		"launcher_logic_tests.cpp",
		"deep_link_tests.cpp",
		"tournament_mode_tests.cpp",
		"server_tls_tests.cpp",
		"single_instance_lock_tests.cpp",
		"deep_link_ipc_tests.cpp",
		"bufferio_tests.cpp",
		"cloud_decks_tests.cpp",
		"judge_client_tests.cpp",
		"segnalazione_tests.cpp",
		"rilevamento_blocco_tests.cpp",
		"replay_oscura_tests.cpp",
		"../gframe/banlist_verify.cpp",
		"../gframe/banlist_diff.cpp",
		"../gframe/cloud_decks.cpp",
		"../gframe/judge_client.cpp",
		"../gframe/segnalazione.cpp",
		"../gframe/rilevamento_blocco.cpp",
		"../gframe/title_verify.cpp",
		"../gframe/title_state.cpp",
		"../gframe/update_verify.cpp",
		"../gframe/launcher_logic.cpp",
		"../gframe/deep_link.cpp",
		"../gframe/tournament_mode.cpp",
		"../gframe/server_tls.cpp",
		"../gframe/single_instance_lock.cpp",
		"../gframe/deep_link_ipc.cpp",
		"../gframe/tls_roots.cpp",
		"../gframe/sha256.cpp",
		"../gframe/tweetnacl/*.c",
		"../gframe/replay_oscura.cpp",
		"../gframe/lzma/Alloc.c",
		"../gframe/lzma/LzFind.c",
		"../gframe/lzma/LzmaDec.c",
		"../gframe/lzma/LzmaEnc.c",
		"../gframe/lzma/LzmaLib.c",
	}

	-- Only server_tls_tests.cpp: the SHA-256 of the embedded TLS roots is
	-- computed with OpenSSL (libssl-dev on the CI runner, already installed).
	links { "crypto" }

	filter "action:not vs*"
		enablewarnings "pedantic"
	filter "configurations:Debug"
		symbols "On"
	filter "configurations:Release"
		optimize "On"
	filter {}
