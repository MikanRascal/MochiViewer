"""Settings' sections, tabs and cards (decision 8, table 8.1; boards 10 to 10f).

The classic panels are first mapped to an area and a group (control-mapping.csv, settings_layout.py);
regroup() then gives every placement its section, tab and card as table 8.1 places it. Nothing is
dropped: a placement this file does not name keeps its classic group, in its classic tab's new home.
Section names are sentence case with "and" for "&" (rule 4.5). The order of sections, tabs and cards
is written here, not left to the order of the classic files.
"""

# The side list: eleven sections of settings, then (under a line) four pages that are not settings.
SECTIONS = ['Graphics', 'Sound and voice', 'Chat and people', 'Camera and movement', 'Controls', 'Combat', 'VR',
            'Privacy and safety', 'Building and uploads', 'Interface', 'Network and updates']
PAGES = ['Performance', 'Debug settings', 'Report a problem', 'About Slipstream']

# The classic area names (control-mapping.csv, settings_meta.py) -> sections.
AREAS = {'Graphics & Display': 'Graphics', 'Audio & Voice': 'Sound and voice', 'Chat & People': 'Chat and people',
         'Camera & Movement': 'Camera and movement', 'Privacy & Safety': 'Privacy and safety',
         'Building & Uploads': 'Building and uploads', 'Interface': 'Interface', 'Network & Cache': 'Network and updates',
         'Advanced & Updates': 'Network and updates', 'Performance + Statistics': 'Performance', 'Logs & Reports': 'Report a problem',
         'About': 'About Slipstream', 'Advanced / Debug': 'Debug settings'}

# Tabs in their order. A section of one tab shows no tab strip (its heading names it).
TABS = {
    'Graphics': ['Rendering', 'Display', 'Avatars', 'Effects', 'World detail'],
    'Sound and voice': ['Sound', 'Voice', 'UI sounds', 'Spatial audio'],
    'Chat and people': ['Conversations', 'Chat bar', 'Alerts', 'Groups', 'Images', 'Commands', 'Away and replies'],
    'Camera and movement': ['Camera', 'Mouse and clicks', 'Movement', 'Camera position'],
    'Controls': ['Keyboard', 'Key bindings', 'Controller modes', 'Controller mappings'],
    'Combat': ['Combat'],
    'VR': ['VR'],
    'Privacy and safety': ['Privacy'],
    'Building and uploads': ['Building and uploads'],
    'Interface': ['General', 'Name tags', 'Colours', 'Skins and fonts', 'Size and tips', 'Menus and renderer'],
    'Network and updates': ['Connection', 'Updates and cache'],
    'Performance': ['Metrics', 'Controls', 'Capture'],
    'Report a problem': ['Report a problem', 'My reports and follow-up', 'Payload preview', 'Usage statistics'],
    'About Slipstream': ['Version and system', 'Credits', 'Licences'],
    'Debug settings': ['Internal settings'],
}

# Cards in their order, per tab (the first column fills before the second: settings_layout balances
# by height). A card not listed follows the listed ones in the classic order.
CARDS = {
    ('Graphics', 'Rendering'): ['Lights and shadows', 'Lights and transparency', '|', 'Atmosphere', 'Reflections', 'Water'],
    ('Graphics', 'Display'): ['Resolution and upscaling', 'Display and frame rate', 'Frame pacing', 'Dynamic range'],
    ('Graphics', 'Effects'): ['Tone and exposure', 'Post effects', 'Rez effects'],
    ('Graphics', 'World detail'): ['Textures and memory', 'Geometry and terrain', 'Terrain', 'Particles'],
    ('Sound and voice', 'Sound'): ['Mixer', 'Media', 'Devices', 'Sound options', 'Sound privacy'],
    ('Sound and voice', 'UI sounds'): ['Chat and messages', 'Friends and groups', 'Your avatar', 'Radar', '|', 'Money, teleports and snapshots', 'Interface',
                                       'Objects', 'Pie menu'],
    ('Chat and people', 'Conversations'): ['Conversations', 'Typing', 'Moderators', 'Incoming conversations', 'Conversation list', 'Contacts list',
                                           '|', 'Transcripts', 'Clear', 'Spelling and translation', 'Chat history', 'Colours'],
    ('Chat and people', 'Chat bar'): ['Chat bar', 'Keys', 'OOC and poses', 'Long messages'],
    ('Chat and people', 'Away and replies'): ['Away', 'Do not disturb', 'Autoresponse', 'Reject'],
    ('Chat and people', 'Alerts'): ['New messages', 'Mentions and friends', 'Other notifications', 'Pop-ups', '|', 'Nearby chat overlay', 'Keyword alerts',
                                    'Tell me', 'Radar reports in nearby chat', 'Window title'],
    ('Camera and movement', 'Camera'): ['View', 'Automatic camera', 'Third-person camera', 'Speed field of view', 'Constraints'],
    ('Camera and movement', 'Mouse and clicks'): ['Clicking in the world', '|', 'Mouselook', 'Dragging'],
    ('Camera and movement', 'Movement'): ['Walking and turning', 'Flying and jumping', 'Your avatar'],
    ('Camera and movement', 'Camera position'): ['Camera offset', 'Focus offset', 'Scale and angle', 'Zoom and smoothing'],
    ('Controls', 'Keyboard'): ['Keyboard', 'Other devices'],
    ('Controls', 'Controller modes'): ['Controller', 'Modes', 'Flycam'],
    ('Controls', 'Controller mappings'): ['Mappings', 'Button', 'Stick', 'Trigger', 'Tuning'],
    ('Combat', 'Combat'): ['Combat', 'Aim down sights', 'Reticle', 'Kill feed', 'Hit marker', 'Pings'],
    ('VR', 'VR'): ['Comfort', 'Moving and turning', 'Your view'],
    ('Privacy and safety', 'Privacy'): ['Privacy', 'Look at', 'Discord', 'RLVa'],
    ('Building and uploads', 'Building and uploads'): ['New prims', 'New scripts', 'Selection', 'Upload folders'],
    ('Interface', 'General'): ['Language', 'Top bar and inventory', 'Lists', 'Accessibility'],
    ('Interface', 'Name tags'): ['Name tags', 'Name lists'],
    ('Interface', 'Colours'): ['Name tags', 'Minimap', 'Effects', 'Windows'],
    ('Interface', 'Skins and fonts'): ['Skins', 'Fonts', 'Pie menu'],
    ('Interface', 'Size and tips'): ['Size', 'Tips', 'Hover text'],
    ('Interface', 'Menus and renderer'): ['Menus', 'Icons', 'Scripts', 'Renderer'],
    ('Network and updates', 'Connection'): ['Connection', 'Web', 'Proxy'],
    ('Network and updates', 'Updates and cache'): ['Updates', 'Cache', 'Back up and restore', 'Login and grids'],
}

# Where a placement goes, by setting ('Binding') or control ('@name'): (section, tab, card). A
# section or tab of None keeps the default the classic tab maps to.
_PLACE = {}
_ORDER = {}   # a placed row's rank in its card: the order it is listed here
def _put(section, tab, card, *keys, order=True):
    for key in keys:
        _PLACE[key] = (section, tab, card)
        if order:
            _ORDER.setdefault(key, len(_ORDER))

# Graphics' cards (board 10b): the features head the card of what they govern.
_put('Graphics', 'Rendering', 'Lights and shadows', 'RenderShadowDetail', 'RenderVKShadowResolution', 'RenderVKSunShadows', 'RenderVKTranslucentShadows',
     'RenderVKProjectorShadows', 'RenderVKRTShadowMaskScale', 'RenderVKRTShadowSoftness', 'RenderVKProjShadowMax', 'RenderVKGI', 'RenderVKGIScale',
     'RenderVKGITraceEvery', 'RenderVKProjStochasticSamples', 'RenderVKProjStochasticAdaptive', 'RenderVKProjStochasticAdaptiveSamples',
     'RenderVKDenoiseAtrous', 'RenderDeferredSSAO', 'RenderVKAOMethod', 'RenderVKAOStandard', 'RenderVKAOStrength', 'RenderVKGTAOQuality',
     'RenderVKSpecularOcclusion', order=False)
_put('Graphics', 'Rendering', 'Lights and transparency', 'RenderLocalLightCount', 'RenderVKBlendMaxLights', 'RenderVKGltfBlendNoAutoMask',
     'RenderVKMBOITHalfRes', 'RenderVKBlendSplitFront', 'RenderVKBlendSplitVolumeQuality', order=False)
_put('Graphics', 'Rendering', 'Atmosphere', 'RenderVKWeatherVramTier', order=False)
# The owner could not find Upscaling under Effects (2026-11-29): it, frame generation and antialiasing
# (which a temporal upscaler replaces) lead Display. The features' own rows follow their heads.
_put('Graphics', 'Display', 'Resolution and upscaling', 'RenderVKUpscaler', 'RenderVKFrameGen', 'RenderFSAAType', 'RenderFSAASamples')
# An Automatic switch stands before the slider it frees.
_put('Graphics', 'Display', 'Dynamic range', 'RenderVKDisplayHDR', 'RenderVKDisplayAutoPaperWhite', 'RenderVKDisplayPaperWhiteNits',
     'RenderVKDisplayAutoPeak', 'RenderVKDisplayPeakNits')
_CARD_RENAME = {('Graphics', 'Post and upscaling'): 'Tone and exposure'}
# Buttons that put a whole card's settings back stand after them (the owner, 2026-11-29).
LAST = {'@Defaults', '@defaults_btn'}

# Sound and voice › UI sounds: one card per kind (board 10d), from the classic panels.
SOUND_PANELS = {'notification_sounds_panel': 'Chat and messages', 'friend_group_sounds_panel': 'Friends and groups',
                'snapshot_sounds_panel': 'Money, teleports and snapshots', 'money_sounds_panel': 'Money, teleports and snapshots',
                'input_sounds_panel': 'Interface', 'alert_sounds_panel': 'Interface', 'object_sounds_panel': 'Objects',
                'avatar_sounds_panel': 'Your avatar', 'radar_sounds_panel': 'Radar', 'pie_sounds_panel': 'Pie menu'}
SOUND_CARDS = {'ui_sound_teleport': 'Money, teleports and snapshots', 'ui_sound_typing': 'Chat and messages', 'typing_sound_check': 'Chat and messages',
               'teleport_sound_check': 'Money, teleports and snapshots', 'notif_sound_teleport': 'Money, teleports and snapshots'}

# Chat and people.
_put('Chat and people', 'Conversations', 'Conversations', 'ChatFontSize', 'ConversationSortOrder', 'ConversationsShowContacts', 'ConversationsNearbyChatAtTop',
     '@nearby_chat_own_window', 'ContactsInConversations', 'UseChatBubbles')
_put('Chat and people', 'Conversations', 'Incoming conversations', '@voice_call_friends_only_check', 'SlipstreamNotifyIncomingMessage',
     'FSOpenIMContainerOnOfflineMessage', 'FSRestoreOpenIMs')
_put('Chat and people', 'Conversations', 'Conversation list', 'ConversationsShowNearbyParticipants', 'ConversationsShowGroupParticipants', 'SLShowIMChiclets')
_put('Chat and people', 'Conversations', 'Transcripts', 'KeepConversationLogTranscripts', 'InstantMessageLogPath', '@log_path_button', 'FSShowTimestampsTranscripts')
_put('Chat and people', 'Conversations', 'Clear', '@delete_transcripts', '@clear_log')
_put('Chat and people', 'Conversations', 'Typing', 'PlayTypingAnim', 'FSSendTypingState', 'FSShowTypingStateInNameTag')
_put('Chat and people', 'Conversations', 'Moderators', 'FSHighlightGroupMods', 'FSModNameStyle', 'FSModTextStyle')
_put('Chat and people', 'Conversations', 'Spelling and translation', '@ok_btn', '@autoreplace_showgui', '@spellcheck_showgui')
_put('Chat and people', 'Conversations', 'Chat history', 'PlainTextChatHistory', 'ChatSystemMessageBrackets', 'FSShowTimestampsNearbyChat', 'IMShowTime',
     'FSSecondsinChatTimestamps', 'FSChatHistoryShowYou', 'ChatHideUnnamedObjectNames', 'ChatHistoryCtrlFSearch')
_put('Chat and people', 'Conversations', 'Contacts list', 'FSFriendListColumnShowPermissions', 'FSFriendListSortOrder')
_put('Chat and people', 'Chat bar', 'Chat bar', 'SlipstreamNearbyChatInput', 'FSShowChatChannel', 'ChatAutocompleteGestures')
_put('Chat and people', 'Chat bar', 'Keys', 'ChatShiftEnterNewline', 'FSUseCtrlShout', 'FSUseShiftWhisper', 'FSUseAltOOC', 'ChatKeyFocusesOpenChatWindow',
     'SlipstreamMouselookChatWindow')
_put('Chat and people', 'Chat bar', 'OOC and poses', 'FSOOCPrefix', 'FSOOCPostfix', 'AutoCloseOOC', 'AllowMUpose')
_put('Chat and people', 'Chat bar', 'Long messages', 'SlipstreamChatAutoSplit', 'SlipstreamChatAutoSplitMarkers')
_put('Chat and people', 'Away and replies', 'Away', 'AFKTimeout', 'FSSendAwayAvatarResponse', 'FSAwayAvatarResponse')
_put('Chat and people', 'Alerts', 'Mentions and friends', 'PlaySoundChatMention', 'ChatPingOnlyUnfocused', 'ChatNeverPingNearby', 'IMFlashOnFriendStatusChange')
_put('Chat and people', 'Away and replies', 'Do not disturb', 'DoNotDisturbModeResponse')
# Colors › Chat: the chat's colours, on the Conversations tab (table 8.1).
_put('Chat and people', 'Conversations', 'Colours', '@user', '@agent', '@friends', '@system', '@script_error', '@direct', '@owner', '@links', '@objects', '@linden')

# Camera and movement (board 10f).
_put('Camera and movement', 'Camera', 'View', 'CameraAngle', 'CameraOffsetScale', 'CameraSmoothZoom', 'UseCinematicCamera', 'CameraMaxRoll', 'CameraFollowJoint',
     'SlipstreamMMBNav', 'SlipstreamMMBNavSensitivity')
_put('Camera and movement', 'Camera', 'Automatic camera', 'EditCameraMovement', 'AppearanceCameraMovement', 'SlipstreamMotionResetsCamera', 'SLCameraModeOverlay')
_put('Camera and movement', 'Camera', 'Speed field of view', 'SlipstreamSpeedFov')
_put('Camera and movement', 'Camera', 'Third-person camera', 'SlipstreamTPSCamera')
_put('Camera and movement', 'Camera', 'Constraints', 'DisableCameraConstraints', 'FSIgnoreSimulatorCameraConstraints')
_put('Camera and movement', 'Mouse and clicks', 'Clicking in the world', '@single_click_action_combo', '@double_click_action_combo', 'SlipstreamMouseWalk',
     'FSBlockClickSit', 'ClickOnAvatarKeepsCamera', 'SlipstreamSelfClickFocusesCamera', 'SlipstreamTouchOwnRiggedMesh')
_put('Camera and movement', 'Mouse and clicks', 'Mouselook', 'MouseSensitivity', 'InvertMouse', 'FirstPersonAvatarVisible', 'FSEnableRightclickMenuInMouselook',
     'SlipstreamMouselookHideUI')
_put('Camera and movement', 'Mouse and clicks', 'Dragging', 'RightClickDragOrbit', 'RightClickOrbitSlopPx', 'MouseReleaseToCenter')
_put('Camera and movement', 'Movement', 'Walking and turning', 'AllowTapTapHoldRun', 'SLStrafeWithAD', 'SlipstreamKeyboardTurnRate', 'ArrowKeysAlwaysMove')
_put('Camera and movement', 'Movement', 'Flying and jumping', 'AutomaticFly', 'SlipstreamNimble')
_put('Camera and movement', 'Movement', 'Your avatar', 'EnableCollisionSounds', 'RenderVKSystemAvatarBody')
VIEW_ADVANCED = {'camera_x': 'Camera offset', 'camera_y': 'Camera offset', 'camera_z': 'Camera offset', 'focus_x': 'Focus offset', 'focus_y': 'Focus offset',
                 'focus_z': 'Focus offset', 'offset_scale_sld': 'Scale and angle', 'offset_scale_ctrl': 'Scale and angle', 'reset_offset_scale': 'Scale and angle',
                 'camera_angle_slider': 'Scale and angle', 'camera_angle_spinner': 'Scale and angle', 'reset_angle': 'Scale and angle',
                 'zoom_time_slider': 'Zoom and smoothing', 'zoom_time_spin': 'Zoom and smoothing', 'reset_zoom_time': 'Zoom and smoothing',
                 'cam_pos_slider': 'Zoom and smoothing', 'cam_pos_spinner': 'Zoom and smoothing', 'cam_pos_reset': 'Zoom and smoothing'}

# Controls.
_put('Controls', 'Keyboard', 'Keyboard', 'LetterKeysFocusChatBar', '@game_control_to_scripts')
_put('Controls', 'Keyboard', 'Other devices', '@joystick_setup_button')
_put('Controls', 'Key bindings', 'Key bindings', 'SlipstreamAltShiftRelocate')
GAME_MODES = {'style_list': 'Controller', 'preset_list': 'Controller', 'preset_save': 'Controller', 'preset_delete': 'Controller', 'pop_out': 'Controller',
              'view_toggle': 'Controller', 'open_gyro': 'Controller', 'open_debug': 'Controller', 'game_control_to_server': 'Controller', 'reset_all': 'Controller',
              'mode_btn_0': 'Modes', 'mode_btn_1': 'Modes', 'mode_btn_2': 'Modes', 'mode_btn_3': 'Modes', 'mode_btn_4': 'Modes', 'action_mode': 'Modes',
              'action_mode_enabled': 'Modes', 'restore_actions_defaults': 'Modes', 'flycam_allow_roll': 'Flycam', 'flycam_speed_factor': 'Flycam',
              'flycam_crosshair': 'Flycam'}
GAME_INSPECTOR = {'inspector_button': 'Button', 'inspector_stick': 'Stick', 'inspector_trigger': 'Trigger', 'inspector_tuning': 'Tuning'}

# Combat: the classic sub-tabs' five cards, after the CombatFX switch.
COMBAT = {'combat_ads': 'Aim down sights', 'combat_reticle': 'Reticle', 'combat_killfeed': 'Kill feed', 'combat_hitmarker': 'Hit marker',
          'combat_pings': 'Pings', 'ping_keys_panel': 'Pings'}

# VR: Graphics' VR rows and Privacy's Safety tab.
_put('VR', 'VR', 'Comfort', 'SlipstreamVRComfortVignette', 'SlipstreamVRSafetyGovernor', 'SlipstreamVRSpaceWarp', 'SlipstreamVRWallFreezesMovement')
_put('VR', 'VR', 'Moving and turning', 'SlipstreamVRSmoothTurn', 'SlipstreamVRSnapTurnDegrees', 'SlipstreamVRSmoothTurnSpeed', 'SlipstreamVRTeleportMove')
_put('VR', 'VR', 'Your view', 'SlipstreamVREyeHeight', 'SlipstreamVRShowBody', 'SlipstreamVRArmTracking', 'SlipstreamVRBodyShare', 'SlipstreamVRFlycamFreezePose',
     '@vr_recenter', '@vr_body_mapping')

# Privacy and safety: one tab, four cards; RLVa is a card of it (table 8.1).
_put('Privacy and safety', 'Privacy', 'Look at', 'SlipstreamLookAtShow', 'SlipstreamLookAtNames', 'SlipstreamLookAtLines', 'SlipstreamLookAtHideSelf',
     'EnableLookAtTarget', 'LimitLookAtTarget', 'LimitLookAtTargetDistance')
_put('Privacy and safety', 'Privacy', 'Discord', 'SlipstreamDiscordEnabled')
_put('Privacy and safety', 'Privacy', 'RLVa', 'RestrainedLove')
_put('Report a problem', 'Usage statistics', 'Usage statistics', '@usage_statistics_enabled', '@usage_statistics_preview')

# Building and uploads.
_put('Building and uploads', 'Building and uploads', 'New prims', 'SlipstreamNewPrimSizeEnabled', 'SlipstreamNewPrimSizeX', 'SlipstreamNewPrimSizeY',
     'SlipstreamNewPrimSizeZ', 'SlipstreamNewPrimPhantom', 'SlipstreamNewPrimPhysical', 'SlipstreamNewPrimTemporary', '@new_prim_texture', '@new_prim_item',
     '@clear_new_prim_item', '@default_creation_permissions')
_put('Building and uploads', 'Building and uploads', 'New scripts', '@default_script_item', '@clear_default_script_item')
_put('Building and uploads', 'Building and uploads', 'Selection', 'RenderVKSelectionStyle')

# Interface.
_put('Interface', 'General', 'Language', 'Language')
_put('Interface', 'General', 'Top bar and inventory', 'FavoritesBarOwnRow', 'InventorySearchPerTab', 'SlipstreamSLTClockSeconds', 'SlipstreamSLTClock24Hour')
_put('Interface', 'General', 'Lists', 'UISmoothScroll')
_put('Interface', 'General', 'Accessibility', 'SLFriendIcon')   # friends: the colour alone by default, the icon on request (2026-11-29)
_put('Interface', 'Name tags', 'Name tags', 'AvatarNameTagMode', 'RenderNameShowSelf', 'NameTagShowUsernames', 'NameTagShowGroupTitles', 'RenderHideGroupTitle',
     'NameTagShowFriends', 'UseDisplayNames')
_put('Interface', 'Name tags', 'Name lists', 'UINewShowUsernames')   # Display Name (user.name) in the new interface's lists (one option, ssnewui::newuiShowUsernames)
_put('Interface', 'Colours', 'Effects', '@effect_color_swatch', 'SlipstreamRainbowEffects', 'ShowSelectionBeam', 'SendSelectionBeam')
_put('Interface', 'Colours', 'Name tags', 'SLClassicNameColors', '@user_nametag_color', '@agent_nametag_color', '@friends_nametag_color',
     '@linden_nametag_color', '@muted_nametag_color', '@background', 'ChatBubbleOpacity', 'SLGroupColors')
_put('Interface', 'Colours', 'Minimap', '@user_minimap_color', '@agent_minimap_color', '@friends_minimap_color', '@linden_minimap_color',
     '@muted_minimap_color')
_put('Interface', 'Colours', 'Windows', 'ActiveFloaterTransparency', 'InactiveFloaterTransparency')
_put('Interface', 'Skins and fonts', 'Skins', 'UIKitTheme', '@skin_list', '@apply_skin', '@add_skin', '@remove_skin', '@add_skin_folder', '@import_fs_skin', '@skin_import_layout')
_put('Interface', 'Skins and fonts', 'Fonts', 'FSFontSettingsFile', '@add_font_btn', 'FSFontSizeAdjustment')
_put('Interface', 'Skins and fonts', 'Pie menu', 'UsePieMenu', 'PieMenuPopupFontEffect', 'PieMenuOuterRingShade', 'OverridePieColors', 'PieMenuOpacity',
     'PieMenuFade', '@pie_bg_color', '@pie_selected_color')
_put('Interface', 'Size and tips', 'Size', '@ui_size_combo', 'UIScaleFactor', 'HUDScaleFactor')
_put('Interface', 'Size and tips', 'Tips', 'ShowHoverTips', 'ShowAllObjectHoverTip', 'FSAdvancedTooltips', 'ShowLandHoverTip', 'ToolTipDelay')
_put('Interface', 'Size and tips', 'Hover text', 'PrimTextVisible', 'PrimTextFadeDistance', 'PrimTextFadeRange', 'PrimTextOpacity')
_put('Interface', 'Menus and renderer', 'Menus', 'UseDebugMenus', 'QAMode')
_put('Interface', 'Menus and renderer', 'Icons', 'SLClassicIcons', 'InventorySystemFolderIconStyle')
_put('Interface', 'Menus and renderer', 'Scripts', 'ScriptDialogLimitations', 'ShowScriptErrors', 'ShowScriptErrorsLocation')
_put('Interface', 'Menus and renderer', 'Renderer', 'UIRenderer', 'SLIgnoreFullbright', 'RenderVKRigWeld', 'SLMotionBlurPreset')

# Network and updates.
_put('Network and updates', 'Connection', 'Connection', 'ThrottleBandwidthKBPS', 'ConnectionPortEnabled', 'ConnectionPort')
_put('Network and updates', 'Connection', 'Web', 'PreferredBrowserBehavior', 'BrowserJavascriptEnabled')
_put('Network and updates', 'Connection', 'Proxy', '@set_proxy', 'BrowserProxyEnabled', 'BrowserProxyAddress', 'BrowserProxyPort', 'Socks5ProxyEnabled',
     'Socks5ProxyHost', 'Socks5ProxyPort', 'Socks5AuthType', '@socks5_username', '@socks5_password', 'HttpProxyType')
_put('Network and updates', 'Updates and cache', 'Updates', 'UpdateCheckEnabled', '@update_check_now', 'UpdateLane', 'UpdaterShowReleaseNotes', 'UpdaterWillingToTest',
     'UpdateAutoInstall')
_put('Network and updates', 'Updates and cache', 'Cache', 'CacheSize', 'CacheLocationTopFolder', '@sound_cache_location', 'SlipstreamSoundCacheSizeMB',
     'SlipstreamKeepDecodedSounds', 'SlipstreamGpuTexCache', 'SlipstreamGpuTexCacheSizeMB')
_put('Network and updates', 'Updates and cache', 'Back up and restore', '@import_from_viewer', '@backup_settings', '@restore_settings', '@export_settings',
     '@first_run_undo')
_put('Network and updates', 'Updates and cache', 'Login and grids', 'AllowMultipleViewers', 'ForceShowGrid', '@remembered_usernames', '@grid_manager')

# Tabs that keep their classic name in a section: (classic area, classic tab) -> (section, tab).
_TAB = {('Chat & People', 'Conversation layout'): ('Chat and people', 'Conversations'),
        ('Chat & People', 'Reject'): ('Chat and people', 'Away and replies'),
        ('Chat & People', 'Autoresponse'): ('Chat and people', 'Away and replies'),
        ('Camera & Movement', 'Movement'): ('Chat and people', 'Away and replies'),
        ('Camera & Movement', 'Camera'): ('Camera and movement', 'Camera'),
        ('Camera & Movement', 'Key bindings'): ('Controls', 'Key bindings'),
        ('Camera & Movement', 'Game controllers'): ('Controls', 'Controller modes'),
        ('Camera & Movement', 'Combat'): ('Combat', 'Combat'),
        ('Graphics & Display', 'VR'): ('VR', 'VR'),
        ('Privacy & Safety', 'Privacy & sharing'): ('Privacy and safety', 'Privacy'),
        ('Privacy & Safety', 'RLVa'): ('Privacy and safety', 'Privacy'),
        ('Privacy & Safety', 'Safety'): ('VR', 'VR'),
        ('Privacy & Safety', 'Telemetry'): ('Report a problem', 'Usage statistics'),
        ('Building & Uploads', 'Building defaults'): ('Building and uploads', 'Building and uploads'),
        ('Building & Uploads', 'Uploads'): ('Building and uploads', 'Building and uploads'),
        ('Interface', 'Language & interface'): ('Interface', 'General'),
        ('Interface', 'Colors'): ('Interface', 'Colours'),
        ('Interface', 'Skins'): ('Interface', 'Skins and fonts'),
        ('Network & Cache', 'Connection & proxy'): ('Network and updates', 'Connection'),
        ('Network & Cache', 'Caches'): ('Network and updates', 'Updates and cache'),
        ('Advanced & Updates', 'Updates'): ('Network and updates', 'Updates and cache'),
        ('Advanced & Updates', 'Diagnostics & advanced'): ('Interface', 'Menus and renderer')}
# Classic groups whose card gets another name.
_CARD = {('Chat and people', 'Reject'): 'Reject', ('Building and uploads', 'Uploads'): 'Upload folders',
         ('Privacy and safety', 'Privacy & sharing'): 'Privacy', ('Privacy and safety', 'RLVa'): 'RLVa', ('Network and updates', 'Caches'): 'Cache',
         ('Network and updates', 'Connection & proxy'): 'Connection', ('Controls', 'Key bindings'): 'Key bindings',
         ('Chat and people', 'Conversation layout'): 'Conversations', ('Building and uploads', 'Building defaults'): 'New prims',
         ('Graphics', 'Lights & shadows'): 'Lights and shadows', ('Graphics', 'Lighting'): 'Lights and shadows',
         ('Graphics', 'Lighting & atmosphere'): 'Lights and transparency'}
META = set(PAGES)


def card_name(name):
    """'Lights & shadows' -> 'Lights and shadows'; 'Rez Effects' -> 'Rez effects' (rule 4.5)."""
    name = name.replace(' & ', ' and ')
    words = name.split(' ')
    return ' '.join([words[0]] + [w.lower() if len(w) > 1 and w[0].isupper() and w[1:].islower() and w not in ('RLVa',) else w for w in words[1:]])


def key(row):
    return row['binding'] or '@' + row['name']


def regroup(rows, features):
    """Each placement's section, tab and card (table 8.1)."""
    known = {r['binding'] for r in rows} | {'@' + r['name'] for r in rows}
    stale = sorted(k for k in list(_PLACE) + list(LABELS) if k not in known)
    if stale:
        raise ValueError('Settings placements or labels name no control: ' + ', '.join(stale))
    for row in rows:
        area, tab, group = row['area'], row['tab'], row['group']
        section = AREAS[area]
        section, tab = _TAB.get((area, tab), (section, tab))
        card = _CARD.get((section, group), group if section in META else card_name(group))
        card = _CARD_RENAME.get((section, card), card)
        # A control by its name first (two controls can share a setting), then by its setting. The
        # pages that are not settings keep their own copies (Performance's quick settings).
        place = None if section in META else _PLACE.get('@' + row['name']) or _PLACE.get(row['binding'])
        ancestors = row.get('ancestors') or []
        if row['file'] == 'floater_preferences_view_advanced.xml':
            section, tab, card = 'Camera and movement', 'Camera position', VIEW_ADVANCED.get(row['name'], 'Camera offset')
            if row['name'] == 'reset_offset_rear':
                card = 'Focus offset' if 'focus' in row['label'].lower() else 'Camera offset'
        elif tab == 'UI sounds':
            stem = row['name'].rsplit('_', 1)[0] if row['name'].endswith(('_play', '_uuid', '_preview', '_reset')) else row['name']
            card = SOUND_CARDS.get(stem) or next((SOUND_PANELS[a] for a in reversed(ancestors) if a in SOUND_PANELS), 'Interface')
        elif row['file'] == 'panel_preferences_game_control.xml':
            inspector = next((GAME_INSPECTOR[a] for a in ancestors if a in GAME_INSPECTOR), None)
            if row['name'] in GAME_MODES:
                tab, card = 'Controller modes', GAME_MODES[row['name']]
            else:
                tab, card = 'Controller mappings', inspector or 'Mappings'
        elif row['file'] == 'panel_preferences_combat.xml':
            card = next((COMBAT[a] for a in reversed(ancestors) if a in COMBAT), 'Combat')
        if place and row['file'] != 'floater_preferences_view_advanced.xml':
            section = place[0] or section
            tab = place[1] or tab
            card = place[2]
        if section == 'Privacy and safety' and card == 'Privacy and sharing':
            card = 'Privacy'
        row['area'], row['tab'], row['group'] = section, tab, card
    # A feature's rows stay together, in its switch's card (compactBody draws them under it).
    parents = {f['key']: f['parent'] for f in features}
    heads = {}
    for row in rows:
        if row.get('feature') and key(row) == parents.get(row['feature']):
            heads.setdefault((row['area'], row['feature']), (row['tab'], row['group']))
    for row in rows:
        if row.get('feature') and (row['area'], row['feature']) in heads:
            row['tab'], row['group'] = heads[(row['area'], row['feature'])]
    # An action stays with the control it belongs to.
    for row in rows:
        if row.get('action_owner'):
            owner = next((r for r in rows if r['file'] == row['file'] and r['name'] == row['action_owner']), None)
            if owner:
                row['area'], row['tab'], row['group'] = owner['area'], owner['tab'], owner['group']
    # The camera position window repeats its slider's setting in a spinner: one row each.
    seen = set()
    for row in rows:
        # (and UI sounds' switches for typing and teleport, which the classic Sound tab repeats)
        if (row['area'], row['tab']) in (('Camera and movement', 'Camera position'), ('Sound and voice', 'UI sounds')) and row['binding'] and row['kind'] != 'button':
            if (row['tab'], row['binding']) in seen:
                row['hidden'] = True
            seen.add((row['tab'], row['binding']))
    for row in rows:
        if row['area'] not in SECTIONS + PAGES:
            raise ValueError('Placement outside the sections: %r %r' % (row['area'], key(row)))
        tabs = TABS.get(row['area'])
        if tabs is not None and row['tab'] not in tabs:
            raise ValueError('Tab %r is not one of %s\'s: %s' % (row['tab'], row['area'], key(row)))


def order(rows):
    """The catalog's order: sections, then tabs, then cards as listed here; the classic order inside."""
    first = {}
    for n, row in enumerate(rows):
        first.setdefault((row['area'], row['tab']), n)
        first.setdefault((row['area'], row['tab'], row['group']), n)
    def rank(n_row):
        n, row = n_row
        areas = SECTIONS + PAGES
        tabs = TABS.get(row['area'], [])
        cards = [c for c in CARDS.get((row['area'], row['tab']), []) if c != '|']
        tab = tabs.index(row['tab']) if row['tab'] in tabs else len(tabs) + first[(row['area'], row['tab'])]
        card = cards.index(row['group']) if row['group'] in cards else len(cards) + first[(row['area'], row['tab'], row['group'])]
        placed = 10 ** 6 if row['area'] in META else _ORDER.get('@' + row['name'], _ORDER.get(row['binding'], 10 ** 6))
        if '@' + row['name'] in LAST:
            placed = 10 ** 7
        return (areas.index(row['area']), tab, card, placed, meta_order(row), n)
    return [row for _, row in sorted(enumerate(rows), key=rank)]


def column_starts():
    """The cards that start a page's next column (a '|' before them in CARDS), as (section, tab, card)."""
    out = []
    for (area, tab), cards in CARDS.items():
        for n, card in enumerate(cards):
            if card == '|' and n + 1 < len(cards):
                out.append((area, tab, cards[n + 1]))
    return out


def meta_order(row):
    """The pages that are not settings open on their main content (was ssnewuiprefsmodel.h's select)."""
    if row['area'] == 'About Slipstream':
        return {'Version and system': 0, 'Credits': 1}.get(row['group'], 2)
    if row['area'] == 'Report a problem':
        return {'Report a problem': 0, 'Payload preview': 1, 'My reports and follow-up': 2}.get(row['group'], 3)
    return 0


# Labels in the boards' words (boards 10, 10d to 10f; rule 4.1), by setting or control. A row the
# classic files label well keeps that label (settings_layout.py tidies it).
LABELS = {
    # Board 10: Conversations.
    'ConversationSortOrder': 'Sort', 'ConversationsShowContacts': 'Contacts tab at the top of the list',
    'ConversationsNearbyChatAtTop': 'Nearby chat at the top of the list', '@nearby_chat_own_window': 'Nearby chat in its own window',
    'ContactsInConversations': 'People button opens Contacts here', 'PlayTypingAnim': 'Play the typing animation when I chat',
    'FSSendTypingState': 'Let people see when I\u2019m typing to them', 'FSShowTypingStateInNameTag': 'Show \u201cTyping\u201d in name tags',
    'KeepConversationLogTranscripts': 'Save', 'InstantMessageLogPath': 'Folder', 'FSShowTimestampsTranscripts': 'Timestamps in transcripts',
    '@ok_btn': 'Translation...', '@autoreplace_showgui': 'Auto-replace...', 'UseChatBubbles': 'Bubble chat over heads',
    # Board 10e: Alerts.
    'PlaySoundChatMention': 'Play a sound when someone mentions me', 'ChatPingOnlyUnfocused': 'No sound for the conversation I\u2019m typing in',
    'IMFlashOnFriendStatusChange': 'Flash a friend\u2019s conversation when they come online or go offline',
    'NearbyChatConsolePersistTime': 'Lines stay for', 'NearbyChatConsoleFadeTime': 'Then fade over',
    'FSKeywordOn': 'Keyword alerts', 'FSKeywords': 'Words', 'FSKeywordColor': 'Colour', 'UISndFSKeywordSound': 'Sound',
    # Board 10f: Mouse and clicks.
    'SlipstreamMouseWalk': 'Both mouse buttons walk', 'FSBlockClickSit': 'A left click never sits me',
    'ClickOnAvatarKeepsCamera': 'Clicking my avatar keeps the camera', 'SlipstreamTouchOwnRiggedMesh': 'Clicks on my worn mesh touch it',
    'MouseSensitivity': 'Mouse sensitivity', 'InvertMouse': 'Invert the mouse', 'FirstPersonAvatarVisible': 'Show my avatar',
    'FSEnableRightclickMenuInMouselook': 'Right-click menus', 'SlipstreamMouselookHideUI': 'Hide the interface',
    'RightClickDragOrbit': 'Right-click drag orbits the camera', 'RightClickOrbitSlopPx': 'Drag starts after',
    'EditCameraMovement': 'Move the camera for building', 'AppearanceCameraMovement': 'Move the camera for appearance',
    # Colours: a swatch is labelled by the text after it in the classic file, not the heading before it.
    '@user_nametag_color': 'Me', '@agent_nametag_color': 'Others', '@friends_nametag_color': 'Friends', '@linden_nametag_color': 'Lindens',
    '@muted_nametag_color': 'Blocked', '@background': 'Name tag background (and bubble chat)', 'ChatBubbleOpacity': 'Name tag background opacity',
    '@user_minimap_color': 'Me', '@agent_minimap_color': 'Others', '@friends_minimap_color': 'Friends', '@linden_minimap_color': 'Lindens',
    '@muted_minimap_color': 'Blocked', '@effect_color_swatch': 'My effects (selection beam)',
    '@user': 'Me', '@agent': 'Others', '@friends': 'Friends', '@system': 'System', '@script_error': 'Errors', '@direct': 'Direct',
    '@owner': 'Owner', '@links': 'Links', '@objects': 'Objects', '@linden': 'Lindens',
    '@pie_bg_color': 'Background colour', '@pie_selected_color': 'Selected slice colour',
    '@ping_wheel_key': 'Ping wheel key', '@ping_key': 'Ping key', '@ping_enemy_key': 'Enemy ping key', '@ping_rally_key': 'Rally ping key',
    'ActiveFloaterTransparency': 'Active window opacity', 'InactiveFloaterTransparency': 'Inactive window opacity',
    # Board 10d: UI sounds, by what makes them.
    'UISndNewIncomingIMSession': 'New conversation', 'UISndNewIncomingGroupIMSession': 'New group chat', 'UISndNewIncomingConfIMSession': 'New conference',
    'UISndNearbyChat': 'Nearby chat', 'UISndObjectIM': 'Object messages', 'UISndChatMention': 'Someone mentions me', 'UISndIncomingVoiceCall': 'Voice call',
    'UISndTeleportOffer': 'Teleport offer', 'UISndInventoryOffer': 'Inventory offer', 'UISndFriendOnline': 'Friend comes online',
    'UISndFriendOffline': 'Friend goes offline', 'UISndFriendshipOffer': 'Friendship offer', 'UISndGroupInvitation': 'Group invitation',
    'UISndGroupNotice': 'Group notice', 'UISndSnapshot': 'Snapshot', 'UISndMoneyChangeUp': 'L$ received', 'UISndMoneyChangeDown': 'L$ paid',
    'UISndObjectCreate': 'Object created', 'UISndObjectRezIn': 'Object rezzed', 'UISndObjectRezOut': 'Object taken', 'UISndTeleportOut': 'Teleport',
    'UISndWindowOpen': 'Window opens', 'UISndWindowClose': 'Window closes', 'UISndClick': 'Click', 'UISndClickRelease': 'Click release',
    'UISndStartIM': 'Start an IM', 'UISndBadKeystroke': 'Bad keystroke', 'UISndInvalidOp': 'Not allowed', 'UISndAlert': 'Alert',
    'UISndRestart': 'Region restart', 'UISndChatPing': 'Ping', 'UISndTyping': 'Typing', 'UISndHealthReductionF': 'Hurt (feminine)',
    'UISndHealthReductionM': 'Hurt (masculine)', 'UISndRadarChatEnter': 'Someone enters chat range', 'UISndRadarChatLeave': 'Someone leaves chat range',
    'UISndRadarDrawEnter': 'Someone enters draw distance', 'UISndRadarDrawLeave': 'Someone leaves draw distance',
    'UISndRadarSimEnter': 'Someone enters the region', 'UISndRadarSimLeave': 'Someone leaves the region', 'UISndRadarAgeAlert': 'New account nearby',
    'UISndPieMenuAppear': 'Pie menu opens', 'UISndPieMenuHide': 'Pie menu closes',
}
for _n in range(8):
    LABELS['UISndPieMenuSliceHighlight%d' % _n] = 'Pie slice %d' % (_n + 1)
# #703 controls pass: units belong in the value ("5 s"), not the label; one name per concept on every
# page; plain words where the classic label was a control's name; a two-state choice named for what it chooses.
LABELS.update({
    'NearbyChatConsoleMaxLines': 'Console shows at most', 'NearbyToastLifeTime': 'Message cards stay for', 'NearbyToastFadingTime': 'Message cards then fade over',
    'GroupSnoozeTime': 'Snoozed group chat stays quiet for', 'ChatImagePreviewMaxHeight': 'Largest preview height', 'ChatImageCacheMB': 'Memory for previews',
    'SlipstreamVRAudioGainDb': 'VR headset gain', 'SlipstreamTPSCameraMode': 'Third-person view', 'SlipstreamTPSCameraDistance': 'Shoulder distance',
    'SlipstreamTPSCameraSide': 'Shoulder side', 'SlipstreamTPSCameraHeight': 'Shoulder height', 'SlipstreamTPSFocusDistance': 'Shoulder focus distance',
    'SlipstreamTPSShoulderOffset': 'Side when behind the avatar', 'SlipstreamSpeedFovMax': 'Extra field of view', 'SlipstreamSpeedFovStartSpeed': 'Starts at',
    'SlipstreamSpeedFovFullSpeed': 'Full at', 'FSKillFeedHoldTime': 'Lines fade after', 'FSKillFeedMaxLines': 'Most lines shown', 'SLPingSeconds': 'Pings last',
    'CacheSize': 'Cache size', 'SlipstreamSoundCacheSizeMB': 'Sound cache size', 'SlipstreamGpuTexCacheSizeMB': 'Texture cache size',
    'LimitLookAtTargetDistance': 'Maximum distance', 'CameraAngle': 'View angle', 'CameraOffsetScale': 'Camera distance',
    'RenderVKSunShadows': 'Sun and moon shadows', 'RenderVKAOStandard': 'Ambient occlusion style', 'SLStrafeWithAD': 'A and D keys',
    'SlipstreamVRTeleportMove': 'Left thumbstick', 'SlipstreamSLTClock24Hour': 'Clock',
    'RenderAvatarComplexityMode': 'Avatar display', 'AvatarNameTagMode': 'Name tags', 'KeepAutoTuneLock': 'Keep auto tuning on for',
    'AutoTuneImpostorFarAwayDistance': 'Distance', 'AutoTuneRenderFarClipMin': 'Lowest draw distance', 'RenderQualityPerformance': 'Quality and speed',
    '@nearby_list': 'Nearby avatars', '@obj_list': 'Your attachments', '@hud_list': 'Your HUDs',
    '@style_list': 'Button labels', '@preset_list': 'Preset', '@action_mode': 'Mode', '@flycam_speed_factor': 'Slow speed',
    '@action_mappings_axes': 'Sticks and triggers', '@action_mappings_buttons': 'Buttons', '@axis_input_selector': 'Axis',
    '@axis_input_glyph_selector': 'Axis glyph', '@analog_action_selector': 'Stick action', '@button_input_selector': 'Button',
    '@button_input_glyph_selector': 'Button glyph', '@binary_action_selector': 'Button action',
    '@mouselook_analog_action_selector': 'Mouselook stick action', '@mouselook_binary_action_selector': 'Mouselook button action',
    '@sit_binary_action_selector': 'Sitting button action', '@cursor_analog_action_selector': 'Cursor stick action',
    '@cursor_binary_action_selector': 'Cursor button action', '@flycam_analog_action_selector': 'Flycam stick action',
    '@flycam_binary_action_selector': 'Flycam button action', '@tune_dead_zone': 'Dead zone', '@tune_outer': 'Full at',
    'UIRenderer': 'Interface renderer', 'UIKitTheme': 'Interface theme', 'InventorySystemFolderIconStyle': 'System folder icons', 'AudioStreamingMusic': 'Streaming music',
    'UINewShowUsernames': 'Append (username) to display names',   # the same words as its menu and command rows
})


def relabel(rows):
    """The boards' labels; a UI sound's switch row is named by its sound (board 10d)."""
    names = {r['binding']: LABELS[r['binding']] for r in rows if r['binding'] in LABELS}
    for row in rows:
        k = key(row)
        if k in LABELS:
            row['label'] = LABELS[k]
        # A sound's switch and its sound share a row: the switch takes the sound's name.
        if row['tab'] == 'UI sounds' and row['name'].endswith('_play'):
            uuid = next((r for r in rows if r['file'] == row['file'] and r['name'] == row['name'][:-5] + '_uuid'), None)
            if uuid and uuid['binding'] in names:
                row['label'] = names[uuid['binding']]
