A moby's glow faces alone drawn in a colour of the mod's (OPENRAC_MOBY_MATERIAL_GLOW; the table is
unchanged), and 1.120 a moby drawn with its class's own model and animation but with textures of the
mod's (moby_textures_at, moby_textures_class), and a mod's skinned mesh posed by the moby's own
joints (OPENRAC_MODEL_GAME_POSE, a flag of openrac_moby_model), and 1.121 a live moby moved to
another place of its level with its sphere, cells and homes, set on the floor (moby_relocate), and
1.122 a moby drawn as another model with that model's own animations, its own class still running
(moby_skin_at, openrac_moby_skin), and 1.123 moby_relocate's NEAREST flag: a point with no floor
moved to the nearest one with a floor (OPENRAC_RELOCATE_NEAREST; the table is unchanged), and 1.124
a mod's own gadgets as items of the game's: in its menus and the hand, used, kept with the save
(gadget_register, gadget_give, gadget_equip, gadget_count, gadget_info, gadget_held, on_gadget), and
1.125 the hero's animations from a mod with his state untouched, and the seq his state asks for
swapped (hero_anim_frames, hero_play_anim, hero_anim_filter), and 1.126 layers of meshes a moby
wears over its own model, put on and taken off one by one, the parts they cover hidden
(moby_layer_at, openrac_moby_layer), and 1.127 the hero's seqs of another level where his class
lacks them, and the game's Glider from a launch pad in any level (hero_seq_import, glider_pad_add,
glider_pad_remove, on_glider; the manifest's "expanded_ram"), and 1.128 a moby's silhouette drawn
through what covers it, as a weapon's sight shows it (moby_xray, openrac_moby_xray), a point of the
world on the screen (world_to_screen, openrac_screen_point) and the camera the frame was drawn with,
its lens included (camera_lens, openrac_camera_lens), and 1.129 a mod's interface drawn with the
game's own 2D: its font with its colour bytes, its help box opened with a mod's text, the sprites of
its menus, its HUD icons, and its loaded sounds by number (gui_draw, gui_text_width, help_box_show,
help_box_close, help_box_state, game_sound_play), and for a level editor's recipes: 1.130 a prop
made solid, the hero standing on it and running into it (prop_solid, openrac_solid), 1.131 a moby of
a loaded class made at any place, a copy of a placed one or bare (moby_create, openrac_moby_create),
1.132 a level's placed mobys hidden, taken out, moved, turned or scaled at each of its loads
(moby_edit, openrac_level_edit), 1.133 its ties hidden or drawn elsewhere at each load (tie_edit),
and 1.134 a moby's own seqs asked for and played (moby_anim_info, openrac_moby_anim,
moby_play_anim), and 1.135 the game's 2D drawn by a mod on the pause menu and the vendor's screen
too, the screen it is on asked for, and the Blitz Gun's own flash hidden while a mod draws a shot of
its own (gui_screen, weapon_flash_hide), and up to four items on the pause menu's Options page
(OPENRAC_UI_PAUSE_ITEMS_COMMANDO_MAX); on Going Commando a moby's joints read as the frame draws
them (moby_joint_position, moby_joint_frame: the hero's too) and its own sounds played
(moby_sound_play), and for every enemy of the game as a Commando: 1.136 the enemies the game brings
into play told before they are drawn (on_moby_born, openrac_moby_born), 1.137 moby_create's copies
of scripted, listed and spawned templates (OPENRAC_CREATE_SCRIPTED, _LISTED, _LIVE), and 1.138 an
enemy's health read and set (moby_health), and 1.140 the hero's weapons aimed by a mod at a point
and a target of its choosing (hero_aim_set, openrac_hero_aim: a shooter's reticle), and 1.141 the
level as the game's camera tests it (OPENRAC_LINE_CAMERA) and the hand gun's own markers left out
while a mod aims, and 1.142 OpenRAC's own fixes and hook points brought in (FollowCamera_ReadStick,
Moby_BoldanClock_Update, Moby_ItemRewardTrigger_Update; no new member of openrac_api) and a moby_hit
with no velocity and a far position given its direction from that place to the victim, and 1.143 a
mod's 2D out to the picture's edges with the HUD (gui_hud_side, OPENRAC_GUI_HUD_LEFT,
OPENRAC_GUI_HUD_RIGHT) and every weapon in the hero's hand aimed by hero_aim_set, its throws landing
on the mod's point. Going Commando also answers collision_line from 1.140.
