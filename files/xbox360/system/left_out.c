/*
LEFT_OUT.C

Halo 360 FPS: what the game on a PC has and the console has not (the dedicated
server, the updater, voice chat, Steam): a function that does nothing for every
name that the rest of the game still calls, and says so the first time. Linked
weak, so a function that the console got since then takes its place. Written out of the objects of a build for a PC (2026-12-07).
Three have a type of their own, for their answer is a fraction or 64 bits long:
a long comes back in another register, and the game would take what lay there.
*/
#include <stdio.h>

static long left_out(const char *name, const char *file, char *said)
{
	if (!*said)
	{
		*said = 1;
		printf("xenon: left out: %s (%s) was called; it does nothing on the console\n", name, file);
	}
	return 0;
}

long WSACleanup(void) { static char said; return left_out("WSACleanup", "xnet.c", &said); }
long WSAGetLastError(void) { static char said; return left_out("WSAGetLastError", "xnet.c", &said); }
long WSAStartup(void) { static char said; return left_out("WSAStartup", "xnet.c", &said); }
long XNetCleanup(void) { static char said; return left_out("XNetCleanup", "xnet.c", &said); }
long XNetCreateKey(void) { static char said; return left_out("XNetCreateKey", "xnet.c", &said); }
long XNetGetEthernetLinkStatus(void) { static char said; return left_out("XNetGetEthernetLinkStatus", "xnet.c", &said); }
long XNetGetTitleXnAddr(void) { static char said; return left_out("XNetGetTitleXnAddr", "xnet.c", &said); }
long XNetRandom(void) { static char said; return left_out("XNetRandom", "xnet.c", &said); }
long XNetRegisterKey(void) { static char said; return left_out("XNetRegisterKey", "xnet.c", &said); }
long XNetStartup(void) { static char said; return left_out("XNetStartup", "xnet.c", &said); }
long XNetUnregisterKey(void) { static char said; return left_out("XNetUnregisterKey", "xnet.c", &said); }
long XNetXnAddrToInAddr(void) { static char said; return left_out("XNetXnAddrToInAddr", "xnet.c", &said); }
long __WSAFDIsSet(void) { static char said; return left_out("__WSAFDIsSet", "xnet.c", &said); }
long halo_server_debug_echo(void) { static char said; return left_out("halo_server_debug_echo", "server_mode.c", &said); }
long halo_server_mode(void) { static char said; return left_out("halo_server_mode", "server_mode.c", &said); }
long halo_ws_accept(void) { static char said; return left_out("halo_ws_accept", "xnet.c", &said); }
long halo_ws_bind(void) { static char said; return left_out("halo_ws_bind", "xnet.c", &said); }
long halo_ws_closesocket(void) { static char said; return left_out("halo_ws_closesocket", "xnet.c", &said); }
long halo_ws_connect(void) { static char said; return left_out("halo_ws_connect", "xnet.c", &said); }
long halo_ws_getpeername(void) { static char said; return left_out("halo_ws_getpeername", "xnet.c", &said); }
long halo_ws_getsockname(void) { static char said; return left_out("halo_ws_getsockname", "xnet.c", &said); }
long halo_ws_getsockopt(void) { static char said; return left_out("halo_ws_getsockopt", "xnet.c", &said); }
long halo_ws_ioctlsocket(void) { static char said; return left_out("halo_ws_ioctlsocket", "xnet.c", &said); }
long halo_ws_listen(void) { static char said; return left_out("halo_ws_listen", "xnet.c", &said); }
long halo_ws_recv(void) { static char said; return left_out("halo_ws_recv", "xnet.c", &said); }
long halo_ws_recvfrom(void) { static char said; return left_out("halo_ws_recvfrom", "xnet.c", &said); }
long halo_ws_select(void) { static char said; return left_out("halo_ws_select", "xnet.c", &said); }
long halo_ws_send(void) { static char said; return left_out("halo_ws_send", "xnet.c", &said); }
long halo_ws_sendto(void) { static char said; return left_out("halo_ws_sendto", "xnet.c", &said); }
long halo_ws_setsockopt(void) { static char said; return left_out("halo_ws_setsockopt", "xnet.c", &said); }
long halo_ws_socket(void) { static char said; return left_out("halo_ws_socket", "xnet.c", &said); }
long master_list_counts(void) { static char said; return left_out("master_list_counts", "master_list.c", &said); }
long master_list_policy(void) { static char said; return left_out("master_list_policy", "master_list.c", &said); }
long master_list_read(void) { static char said; return left_out("master_list_read", "master_list.c", &said); }
long network_version_advertised(void) { static char said; return left_out("network_version_advertised", "p2p_lobby.c", &said); }
long p2p_blake2b_256(void) { static char said; return left_out("p2p_blake2b_256", "p2p_crypto.c", &said); }
long p2p_discord_identity(void) { static char said; return left_out("p2p_discord_identity", "p2p.c", &said); }
long p2p_discord_sanitize(void) { static char said; return left_out("p2p_discord_sanitize", "p2p_discord.c", &said); }
long p2p_hand_off_invite(void) { static char said; return left_out("p2p_hand_off_invite", "p2p.c", &said); }
long p2p_hardware_id(void) { static char said; return left_out("p2p_hardware_id", "p2p.c", &said); }
long p2p_hardware_id_sanitize(void) { static char said; return left_out("p2p_hardware_id_sanitize", "p2p.c", &said); }
long p2p_hex(void) { static char said; return left_out("p2p_hex", "p2p.c", &said); }
long p2p_hosting_listed(void) { static char said; return left_out("p2p_hosting_listed", "p2p_lobby.c", &said); }
long p2p_invite_link(void) { static char said; return left_out("p2p_invite_link", "p2p.c", &said); }
long p2p_join_invite(void) { static char said; return left_out("p2p_join_invite", "p2p.c", &said); }
long p2p_join_listing(void) { static char said; return left_out("p2p_join_listing", "p2p.c", &said); }
long p2p_join_progress(void) { static char said; return left_out("p2p_join_progress", "p2p.c", &said); }
long p2p_join_refused(void) { static char said; return left_out("p2p_join_refused", "p2p.c", &said); }
long p2p_joined_listed_host(void) { static char said; return left_out("p2p_joined_listed_host", "p2p.c", &said); }
long p2p_listing_unlock(void) { static char said; return left_out("p2p_listing_unlock", "p2p_lobby.c", &said); }
long p2p_lobby_brokers_reached(void) { static char said; return left_out("p2p_lobby_brokers_reached", "p2p_lobby.c", &said); }
long p2p_lobby_browse(void) { static char said; return left_out("p2p_lobby_browse", "p2p_lobby.c", &said); }
long p2p_lobby_filter(void) { static char said; return left_out("p2p_lobby_filter", "p2p_lobby.c", &said); }
long p2p_lobby_games(void) { static char said; return left_out("p2p_lobby_games", "p2p_lobby.c", &said); }
long p2p_lobby_mark_failed(void) { static char said; return left_out("p2p_lobby_mark_failed", "p2p_lobby.c", &said); }
long p2p_lobby_newer_games(void) { static char said; return left_out("p2p_lobby_newer_games", "p2p_lobby.c", &said); }
long p2p_lobby_refresh(void) { static char said; return left_out("p2p_lobby_refresh", "p2p_lobby.c", &said); }
long p2p_lobby_shown(void) { static char said; return left_out("p2p_lobby_shown", "p2p_lobby.c", &said); }
long p2p_lobby_sort(void) { static char said; return left_out("p2p_lobby_sort", "p2p_lobby.c", &said); }
long p2p_lobby_sort_parse(void) { static char said; return left_out("p2p_lobby_sort_parse", "p2p_lobby.c", &said); }
long p2p_lobby_sort_text(void) { static char said; return left_out("p2p_lobby_sort_text", "p2p_lobby.c", &said); }
long p2p_nat_strict(void) { static char said; return left_out("p2p_nat_strict", "p2p.c", &said); }
long p2p_peer_address(void) { static char said; return left_out("p2p_peer_address", "p2p.c", &said); }
long p2p_peer_endpoint_address(void) { static char said; return left_out("p2p_peer_endpoint_address", "p2p.c", &said); }
long p2p_peer_key_hash(void) { static char said; return left_out("p2p_peer_key_hash", "p2p.c", &said); }
long p2p_peer_ping(void) { static char said; return left_out("p2p_peer_ping", "p2p.c", &said); }
long p2p_peer_reached(void) { static char said; return left_out("p2p_peer_reached", "p2p.c", &said); }
long p2p_reach_player(void) { static char said; return left_out("p2p_reach_player", "p2p.c", &said); }
long p2p_set_answering_players(void) { static char said; return left_out("p2p_set_answering_players", "p2p.c", &said); }
long p2p_set_game_listing(void) { static char said; return left_out("p2p_set_game_listing", "p2p_lobby.c", &said); }
long p2p_set_game_player_counts(void) { static char said; return left_out("p2p_set_game_player_counts", "p2p.c", &said); }
long p2p_set_hosting_allowed(void) { static char said; return left_out("p2p_set_hosting_allowed", "p2p.c", &said); }
long p2p_set_hosting_password(void) { static char said; return left_out("p2p_set_hosting_password", "p2p_lobby.c", &said); }
long p2p_set_hosting_public(void) { static char said; return left_out("p2p_set_hosting_public", "p2p_lobby.c", &said); }
long p2p_sha256(void) { static char said; return left_out("p2p_sha256", "p2p_crypto.c", &said); }
long p2p_take_clipboard_text(void) { static char said; return left_out("p2p_take_clipboard_text", "p2p.c", &said); }
long player_link_begin(void) { static char said; return left_out("player_link_begin", "player_link.c", &said); }
long player_link_join_fill(void) { static char said; return left_out("player_link_join_fill", "player_link.c", &said); }
long player_link_join_refused(void) { static char said; return left_out("player_link_join_refused", "player_link.c", &said); }
long player_link_join_reset(void) { static char said; return left_out("player_link_join_reset", "player_link.c", &said); }
long player_link_master_state(void) { static char said; return left_out("player_link_master_state", "player_link.c", &said); }
long player_link_needed_master(void) { static char said; return left_out("player_link_needed_master", "player_link.c", &said); }
long player_link_pass_shown(void) { static char said; return left_out("player_link_pass_shown", "player_link.c", &said); }
long player_link_server_check(void) { static char said; return left_out("player_link_server_check", "player_link.c", &said); }
long player_link_start(void) { static char said; return left_out("player_link_start", "player_link.c", &said); }
long player_link_state(void) { static char said; return left_out("player_link_state", "player_link.c", &said); }
long player_link_unlink(void) { static char said; return left_out("player_link_unlink", "player_link.c", &said); }
long posix_command_line_argument(void) { static char said; return left_out("posix_command_line_argument", "posix_net.c", &said); }
long posix_mcc_preview_read(void) { static char said; return left_out("posix_mcc_preview_read", "posix_mcc_preview.c", &said); }
long posix_mcc_share_close(void) { static char said; return left_out("posix_mcc_share_close", "posix_mcc_share.c", &said); }
long posix_mcc_share_open(void) { static char said; return left_out("posix_mcc_share_open", "posix_mcc_share.c", &said); }
long posix_mcc_share_path_safe(void) { static char said; return left_out("posix_mcc_share_path_safe", "posix_mcc_share.c", &said); }
long posix_mcc_share_publish(void) { static char said; return left_out("posix_mcc_share_publish", "posix_mcc_share.c", &said); }
long posix_mcc_share_remove(void) { static char said; return left_out("posix_mcc_share_remove", "posix_mcc_share.c", &said); }
long posix_random_bytes(void) { static char said; return left_out("posix_random_bytes", "posix_net.c", &said); }
long posix_server_cpu_milliseconds(void) { static char said; return left_out("posix_server_cpu_milliseconds", "posix_server.c", &said); }
long posix_server_private_file(void) { static char said; return left_out("posix_server_private_file", "posix_server.c", &said); }
long posix_server_quit_deadline(void) { static char said; return left_out("posix_server_quit_deadline", "posix_server.c", &said); }
long posix_server_resident_bytes(void) { static char said; return left_out("posix_server_resident_bytes", "posix_server.c", &said); }
long long posix_server_unix_milliseconds(void) { static char said; return left_out("posix_server_unix_milliseconds", "posix_server.c", &said); }
long posix_server_unix_seconds(void) { static char said; return left_out("posix_server_unix_seconds", "posix_server.c", &said); }
long posix_server_write_file(void) { static char said; return left_out("posix_server_write_file", "posix_server.c", &said); }
long server_console_capture_begin(void) { static char said; return left_out("server_console_capture_begin", "server_console.c", &said); }
long server_console_capture_end(void) { static char said; return left_out("server_console_capture_end", "server_console.c", &said); }
long server_console_frame(void) { static char said; return left_out("server_console_frame", "server_console.c", &said); }
long server_console_free(void) { static char said; return left_out("server_console_free", "server_console.c", &said); }
long server_console_line_is_secret(void) { static char said; return left_out("server_console_line_is_secret", "server_console.c", &said); }
long server_console_next(void) { static char said; return left_out("server_console_next", "server_console.c", &said); }
long server_console_output(void) { static char said; return left_out("server_console_output", "server_console.c", &said); }
long server_event_add(void) { static char said; return left_out("server_event_add", "server_events.c", &said); }
long server_event_add_addressed(void) { static char said; return left_out("server_event_add_addressed", "server_events.c", &said); }
long server_gametype_file_name_valid(void) { static char said; return left_out("server_gametype_file_name_valid", "server_toml.c", &said); }
long server_gametype_file_parse(void) { static char said; return left_out("server_gametype_file_parse", "server_toml.c", &said); }
long server_gametype_file_read(void) { static char said; return left_out("server_gametype_file_read", "server_toml.c", &said); }
long server_gametype_saved_read(void) { static char said; return left_out("server_gametype_saved_read", "server_toml.c", &said); }
long server_gametypes_folder(void) { static char said; return left_out("server_gametypes_folder", "server_toml.c", &said); }
long server_http_capabilities(void) { static char said; return left_out("server_http_capabilities", "server_http.c", &said); }
long server_http_main_thread(void) { static char said; return left_out("server_http_main_thread", "server_http.c", &said); }
long server_json_array_begin(void) { static char said; return left_out("server_json_array_begin", "server_json.c", &said); }
long server_json_array_end(void) { static char said; return left_out("server_json_array_end", "server_json.c", &said); }
long server_json_begin(void) { static char said; return left_out("server_json_begin", "server_json.c", &said); }
long server_json_boolean(void) { static char said; return left_out("server_json_boolean", "server_json.c", &said); }
long server_json_document_free(void) { static char said; return left_out("server_json_document_free", "server_json.c", &said); }
long server_json_element(void) { static char said; return left_out("server_json_element", "server_json.c", &said); }
long server_json_free(void) { static char said; return left_out("server_json_free", "server_json.c", &said); }
long server_json_get_boolean(void) { static char said; return left_out("server_json_get_boolean", "server_json.c", &said); }
long server_json_get_string(void) { static char said; return left_out("server_json_get_string", "server_json.c", &said); }
long server_json_integer(void) { static char said; return left_out("server_json_integer", "server_json.c", &said); }
long server_json_member(void) { static char said; return left_out("server_json_member", "server_json.c", &said); }
long server_json_null(void) { static char said; return left_out("server_json_null", "server_json.c", &said); }
long server_json_object_begin(void) { static char said; return left_out("server_json_object_begin", "server_json.c", &said); }
long server_json_object_end(void) { static char said; return left_out("server_json_object_end", "server_json.c", &said); }
long server_json_parse(void) { static char said; return left_out("server_json_parse", "server_json.c", &said); }
long server_json_real(void) { static char said; return left_out("server_json_real", "server_json.c", &said); }
long server_json_string(void) { static char said; return left_out("server_json_string", "server_json.c", &said); }
long server_json_string_length(void) { static char said; return left_out("server_json_string_length", "server_json.c", &said); }
long server_json_text(void) { static char said; return left_out("server_json_text", "server_json.c", &said); }
long server_log(void) { static char said; return left_out("server_log", "server_log.c", &said); }
long server_log_latest(void) { static char said; return left_out("server_log_latest", "server_log.c", &said); }
long server_log_private(void) { static char said; return left_out("server_log_private", "server_log.c", &said); }
long server_log_read(void) { static char said; return left_out("server_log_read", "server_log.c", &said); }
long server_log_set_json(void) { static char said; return left_out("server_log_set_json", "server_log.c", &said); }
long server_maps_each(void) { static char said; return left_out("server_maps_each", "server_rotation.c", &said); }
long server_master_identity(void) { static char said; return left_out("server_master_identity", "server_master.c", &said); }
long server_master_publisher(void) { static char said; return left_out("server_master_publisher", "server_master.c", &said); }
long server_master_set_state(void) { static char said; return left_out("server_master_set_state", "server_master.c", &said); }
long server_master_start_host(void) { static char said; return left_out("server_master_start_host", "server_master.c", &said); }
long server_master_status(void) { static char said; return left_out("server_master_status", "server_master.c", &said); }
long server_master_stop(void) { static char said; return left_out("server_master_stop", "server_master.c", &said); }
long server_mode_build(void) { static char said; return left_out("server_mode_build", "server_mode.c", &said); }
long server_mode_exit(void) { static char said; return left_out("server_mode_exit", "server_mode.c", &said); }
long server_mode_fatal(void) { static char said; return left_out("server_mode_fatal", "server_mode.c", &said); }
long server_mode_frame_times(void) { static char said; return left_out("server_mode_frame_times", "server_mode.c", &said); }
long server_mode_pace_frame(void) { static char said; return left_out("server_mode_pace_frame", "server_mode.c", &said); }
long server_mode_process_id(void) { static char said; return left_out("server_mode_process_id", "server_mode.c", &said); }
long server_mode_set_idle(void) { static char said; return left_out("server_mode_set_idle", "server_mode.c", &said); }
long server_mode_signals(void) { static char said; return left_out("server_mode_signals", "server_mode.c", &said); }
long server_mode_start(void) { static char said; return left_out("server_mode_start", "server_mode.c", &said); }
long server_mode_started(void) { static char said; return left_out("server_mode_started", "server_mode.c", &said); }
double server_mode_uptime(void) { static char said; return left_out("server_mode_uptime", "server_mode.c", &said); }
long server_netlist_count_refusal(void) { static char said; return left_out("server_netlist_count_refusal", "server_netlist.c", &said); }
long server_netlist_describe(void) { static char said; return left_out("server_netlist_describe", "server_netlist.c", &said); }
long server_netlist_fetch_now(void) { static char said; return left_out("server_netlist_fetch_now", "server_netlist.c", &said); }
long server_netlist_held(void) { static char said; return left_out("server_netlist_held", "server_netlist.c", &said); }
long server_netlist_listed(void) { static char said; return left_out("server_netlist_listed", "server_netlist.c", &said); }
long server_netlist_reload(void) { static char said; return left_out("server_netlist_reload", "server_netlist.c", &said); }
long server_role_name(void) { static char said; return left_out("server_role_name", "server_console.c", &said); }
long server_rotation_parse(void) { static char said; return left_out("server_rotation_parse", "server_rotation.c", &said); }
long server_rotation_parse_entry(void) { static char said; return left_out("server_rotation_parse_entry", "server_rotation.c", &said); }
long server_rotation_playable(void) { static char said; return left_out("server_rotation_playable", "server_rotation.c", &said); }
long server_rotation_resolve(void) { static char said; return left_out("server_rotation_resolve", "server_rotation.c", &said); }
long server_rotation_text(void) { static char said; return left_out("server_rotation_text", "server_rotation.c", &said); }
long server_rule_definition_count(void) { static char said; return left_out("server_rule_definition_count", "server_rotation.c", &said); }
long server_rule_find(void) { static char said; return left_out("server_rule_find", "server_rotation.c", &said); }
long steam_screen_back(void) { static char said; return left_out("steam_screen_back", "steam_screen.c", &said); }
long steam_screen_choose(void) { static char said; return left_out("steam_screen_choose", "steam_screen.c", &said); }
long steam_screen_chosen(void) { static char said; return left_out("steam_screen_chosen", "steam_screen.c", &said); }
long steam_screen_close(void) { static char said; return left_out("steam_screen_close", "steam_screen.c", &said); }
long steam_screen_count(void) { static char said; return left_out("steam_screen_count", "steam_screen.c", &said); }
long steam_screen_details(void) { static char said; return left_out("steam_screen_details", "steam_screen.c", &said); }
long steam_screen_first(void) { static char said; return left_out("steam_screen_first", "steam_screen.c", &said); }
long steam_screen_open(void) { static char said; return left_out("steam_screen_open", "steam_screen.c", &said); }
long steam_screen_picture(void) { static char said; return left_out("steam_screen_picture", "steam_screen.c", &said); }
long steam_screen_poll(void) { static char said; return left_out("steam_screen_poll", "steam_screen.c", &said); }
long steam_screen_row(void) { static char said; return left_out("steam_screen_row", "steam_screen.c", &said); }
long steam_screen_set_chosen(void) { static char said; return left_out("steam_screen_set_chosen", "steam_screen.c", &said); }
long steam_screen_set_first(void) { static char said; return left_out("steam_screen_set_first", "steam_screen.c", &said); }
long steam_screen_text_caption(void) { static char said; return left_out("steam_screen_text_caption", "steam_screen.c", &said); }
long steam_screen_text_typed(void) { static char said; return left_out("steam_screen_text_typed", "steam_screen.c", &said); }
long steam_screen_text_wanted(void) { static char said; return left_out("steam_screen_text_wanted", "steam_screen.c", &said); }
long steam_screen_view(void) { static char said; return left_out("steam_screen_view", "steam_screen.c", &said); }
long steam_workshop_count(void) { static char said; return left_out("steam_workshop_count", "steam_workshop.c", &said); }
long steam_workshop_item_title(void) { static char said; return left_out("steam_workshop_item_title", "steam_workshop.c", &said); }
long steam_workshop_map(void) { static char said; return left_out("steam_workshop_map", "steam_workshop.c", &said); }
long steam_workshop_package_folder(void) { static char said; return left_out("steam_workshop_package_folder", "steam_workshop.c", &said); }
long steam_workshop_read_item(void) { static char said; return left_out("steam_workshop_read_item", "steam_workshop.c", &said); }
long steam_workshop_read_map(void) { static char said; return left_out("steam_workshop_read_map", "steam_workshop.c", &said); }
long steam_workshop_resource_path(void) { static char said; return left_out("steam_workshop_resource_path", "steam_workshop.c", &said); }
long steam_workshop_scan(void) { static char said; return left_out("steam_workshop_scan", "steam_workshop.c", &said); }
long updater_poll(void) { static char said; return left_out("updater_poll", "updater.c", &said); }
long updater_server_available(void) { static char said; return left_out("updater_server_available", "updater.c", &said); }
long updater_server_available_network_version(void) { static char said; return left_out("updater_server_available_network_version", "updater.c", &said); }
long updater_server_check(void) { static char said; return left_out("updater_server_check", "updater.c", &said); }
long updater_server_install_poll(void) { static char said; return left_out("updater_server_install_poll", "updater.c", &said); }
long updater_server_install_start(void) { static char said; return left_out("updater_server_install_start", "updater.c", &said); }
long updater_start(void) { static char said; return left_out("updater_start", "updater.c", &said); }
long voice_audio_encode(void) { static char said; return left_out("voice_audio_encode", "voice_audio.c", &said); }
long voice_audio_forget(void) { static char said; return left_out("voice_audio_forget", "voice_audio.c", &said); }
long voice_audio_forget_all(void) { static char said; return left_out("voice_audio_forget_all", "voice_audio.c", &said); }
float voice_audio_level(void) { static char said; return left_out("voice_audio_level", "voice_audio.c", &said); }
long voice_audio_microphone(void) { static char said; return left_out("voice_audio_microphone", "voice_audio.c", &said); }
long voice_audio_mix(void) { static char said; return left_out("voice_audio_mix", "voice_audio.c", &said); }
long voice_audio_play(void) { static char said; return left_out("voice_audio_play", "voice_audio.c", &said); }
long voice_audio_read_frame(void) { static char said; return left_out("voice_audio_read_frame", "voice_audio.c", &said); }
long voice_audio_set_volume(void) { static char said; return left_out("voice_audio_set_volume", "voice_audio.c", &said); }
long workshop_authors_get(void) { static char said; return left_out("workshop_authors_get", "workshop_authors.c", &said); }
long workshop_collection_count(void) { static char said; return left_out("workshop_collection_count", "workshop_collections.c", &said); }
long workshop_collection_name(void) { static char said; return left_out("workshop_collection_name", "workshop_collections.c", &said); }
long workshop_collections_of_item(void) { static char said; return left_out("workshop_collections_of_item", "workshop_collections.c", &said); }

char server_rule_definitions[1944] __attribute__((aligned(8))); /* server_rotation.c */
