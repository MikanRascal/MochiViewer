"""Canonical Settings tabs, feature dependencies, action ownership and GPU scope associations.

GPU rows associate existing scopes with settings; none is a measured marginal setting
cost. Each badge uses ONE observed scope (or alternative spelling), never an envelope
plus children or an unverified async sum. Empty scope lists intentionally show unavailable.
"""
import re

FEATURES=[]
def feature(key,label,parent,children='',*,area='Graphics & Display',group='',requires='',invert=False):
    FEATURES.append(dict(key=key,label=label,parent=parent,children=children.split(),area=area,group=group,requires=requires,invert=invert))
feature('sun-shadows','Shadows','RenderShadowDetail','RenderVKSunShadows RenderVKShadowResolution RenderVKRTShadowMaskScale RenderVKRTShadowSoftness RenderVKTranslucentShadows',group='Lights & shadows')
feature('projector-shadows','Projector shadows','RenderVKProjectorShadows','RenderVKProjShadowMax RenderVKPointShadowMaps RenderVKProjStochasticSamples RenderVKProjStochasticAdaptive RenderVKProjStochasticAdaptiveSamples',group='Lights & shadows',requires='RenderShadowDetail>1')
feature('gi','Global illumination','RenderVKGI','RenderVKGIScale RenderVKGITraceEvery',group='Lighting')
feature('ao','Ambient occlusion','RenderDeferredSSAO','RenderVKAOMethod RenderVKAOStandard RenderVKAOStrength RenderVKGTAOQuality RenderVKSpecularOcclusion',group='Lighting')
feature('sky','Physical sky','RenderVKPhysicalSky','RenderVKPhysicalNight RenderVKSkyAltitudeOffset',group='Atmosphere')
feature('fog','Volumetric fog','RenderVKVolumetricFog','RenderVKVolumetricFogQuality',group='Atmosphere')
feature('clouds','Volumetric clouds','RenderVKVolumetricClouds','RenderVKVolCloudQuality RenderVKVolCloudShadows',group='Atmosphere')
feature('particle-fog','Particle fog','RenderVKParticleFog','RenderVKParticleFogQuality',group='Atmosphere')
feature('godrays','God rays','RenderVKGodRays','RenderVKGodRaysIntensity',group='Atmosphere')
feature('horizon-lod','Distant region proxies (experimental)','RenderVKHorizonLOD','RenderVKHorizonDistance RenderVKHorizonVramMB RenderVKHorizonTextures RenderVKHorizonFoliage RenderVKHorizonStatusHud',group='Atmosphere')
feature('water','Transparent water','RenderTransparentWater','@WaterEffectsButton',group='Water')
feature('probes','Reflection probes','RenderReflectionsEnabled','RenderReflectionProbeDetail RenderReflectionProbeLevel RenderReflectionProbeCount RenderReflectionProbeResolution RenderVKProbeFormat',group='Reflections')
feature('rt-reflections','Ray-traced reflections','RenderVKRTReflections','RenderVKLightGrid',group='Reflections',requires='RenderVKRayTracing>0')
feature('mirrors','Mirrors','RenderMirrors','RenderHeroProbeResolution RenderHeroProbeUpdateRate RenderHeroProbeDistance RenderVKMirrorResScale',group='Reflections',requires='RenderReflectionsEnabled>0')
feature('hdr','HDR display','RenderVKDisplayHDR','RenderVKDisplayPaperWhiteNits RenderVKDisplayAutoPaperWhite RenderVKDisplayPeakNits RenderVKDisplayAutoPeak',group='Dynamic range')
feature('upscale','Upscaling','RenderVKUpscaler','RenderVKDlssRayReconstruction RenderVKRenderScale RenderCASSharpness @DlssManagerButton',group='Upscaling')
feature('framegen','Frame generation','RenderVKFrameGen','RenderVKFrameGenGenerator',group='Upscaling')
feature('motion-blur','Motion blur','RenderVKMotionBlur','RenderVKMotionBlurShutter',group='Post effects')
feature('bloom','Bloom','RenderGlow','RenderBloomStrength RenderBloomThreshold SlipstreamBloomSaturationPreserve SlipstreamBloomHuePreserveHighlights',group='Post effects')
feature('dof','Depth of field','RenderDepthOfField','RenderDepthOfFieldNearBlur',group='Post effects')
feature('cel','Cel shading','RenderVKCel','RenderVKCelScope RenderVKCelOutlineWidth',group='Post effects')
feature('fx','Post-processing presets','@FxEnabled','@FxPresetCombo',group='Post effects')
feature('terrain','Smooth terrain','RenderVKTerrainSmooth','RenderVKTerrainSmoothDetail',group='Terrain')
feature('particles','Particles','RenderMaxPartCount','RenderVKParticleShadows RenderVKParticleLowRes',group='Particles')
feature('voice','Voice chat','EnableVoiceChat','VoiceNoiseSuppressionLevel VoiceHearEveryoneEqually LipSyncEnabled VoiceEchoCancellation PushToTalkToggle VoiceAutomaticGainControl VoiceVisualizerEnabled VoiceEarLocation',area='Audio & Voice',group='Voice')
feature('voice-test','Microphone test','ShowDeviceSettings','VoiceInputAudioDevice VoiceOutputAudioDevice AudioLevelMic @unmute_btn',area='Audio & Voice',group='Voice',requires='EnableVoiceChat>0')
feature('media','Streaming media','AudioStreamingMedia','MediaSoundsEarLocation ParcelMediaAutoPlayEnable MediaFirstClickInteract MediaShowOnOthers MediaAutoPlayHuds',area='Audio & Voice',group='Media')
feature('acoustics','Spatial acoustics','AudioAcoustics','AudioAcousticsReverbLevel AudioAcousticsBounce AudioAcousticsEarlyGain AudioAcousticsBoundaryBass AudioAcousticsSnowAbsorb',area='Audio & Voice',group='Spatial audio')
feature('speakers','Parcel speakers','ParcelAudioSpeakers','ParcelAudioSpeakerDoppler ParcelAudioDiffuseReverb ParcelAudioSpeakersOutside',area='Audio & Voice',group='Spatial audio')
feature('emitter-list','Sound emitter filtering','SLSoundEmitterBlacklist','@sound_emitter_blacklist_btn',area='Audio & Voice',group='Sound privacy')

# Equivalent settings with modifiers outside Graphics. Prefixes expand only over
# current inventoried controls in the same area; source callbacks remain authority.
PATTERNS=[
 ('chat-images','Image previews','ChatImagePreviews','ChatImage','Chat & People','Images'),
 ('chat-commands','Chat commands','SlipstreamChatCommandEnable','SlipstreamChatCommand','Chat & People','Commands'),
 ('third-person','Third-person camera','SlipstreamTPSCamera','SlipstreamTPS','Camera & Movement','Camera'),
 ('speed-fov','Speed field of view','SlipstreamSpeedFov','SlipstreamSpeedFov','Camera & Movement','Camera'),
 ('hit-marker','Hit marker','FSHitMarkerEnabled','FSHitMarker','Camera & Movement','Combat'),
 ('kill-feed','Kill feed','FSKillFeedEnabled','FSKillFeed','Camera & Movement','Combat'),
 ('discord','Discord presence','SlipstreamDiscordEnabled','SlipstreamDiscord','Privacy & Safety','Privacy & sharing'),
 ('rlva','RLVa','RestrainedLove','RestrainedLove','Privacy & Safety','RLVa'),
 ('pie-menu','Pie menu','UsePieMenu','PieMenu','Interface','Skins'),
]
feature('autoresponse','Autoresponse','SlipstreamAutoresponseEnable','SlipstreamAutoresponse FSShowAutorespondInNametag @autoresponse_item',area='Chat & People',group='Autoresponse')
feature('autoresponse-other','Response to non-friends','SlipstreamAutoresponseNotFriendEnable','SlipstreamAutoresponseNotFriend',area='Chat & People',group='Autoresponse')
feature('away-response','Away response','FSSendAwayAvatarResponse','FSAwayAvatarResponse',area='Chat & People',group='Autoresponse')
feature('http-proxy','Web proxy','BrowserProxyEnabled','BrowserProxyAddress BrowserProxyPort',area='Network & Cache',group='Connection & proxy')
feature('socks-proxy','SOCKS proxy','Socks5ProxyEnabled','Socks5ProxyHost Socks5ProxyPort Socks5AuthType @socks5_username @socks5_password',area='Network & Cache',group='Connection & proxy')
feature('connection-port','Custom connection port','ConnectionPortEnabled','ConnectionPort',area='Network & Cache',group='Connection & proxy')

feature('new-prim-size','Default primitive size','SlipstreamNewPrimSizeEnabled','SlipstreamNewPrimSizeX SlipstreamNewPrimSizeY SlipstreamNewPrimSizeZ',area='Building & Uploads',group='Building defaults')
feature('gpu-texture-cache','GPU-ready texture cache','SlipstreamGpuTexCache','SlipstreamGpuTexCacheSizeMB',area='Network & Cache',group='Caches')
feature('avatar-distance-limit','Simplify distant avatars','AutoTuneImpostorByDistEnabled','AutoTuneImpostorFarAwayDistance',area='Performance + Statistics',group='Auto tuning')
feature('keywords','Keyword alerts','FSKeywordOn','FSKeywordInChat FSKeywordInIM FSKeywordSpeakersName FSKeywordCaseSensitive FSKeywordMatchWholeWords FSKeywords FSKeywordChangeColor FSKeywordColor PlayModeUISndFSKeywordSound UISndFSKeywordSound',area='Chat & People',group='Alerts')

# A plain setting greyed out while another (a checkbox) is on -- both stay ordinary rows side by
# side, unlike a feature's collapsible card. setting -> (the setting whose non-zero value disables
# it, the note the greyed row shows).
DISABLED_BY={
 # Pause rendering while not focused (#1516): nothing renders in the background, so the
 # background frame-rate limit has nothing to limit.
 'BackgroundFPSLimit':('BackgroundPauseRendering','Not used while rendering pauses in the background'),
 # An Automatic switch and its slider (#703 controls pass): the slider is set by hand only when the
 # switch is off (the classic floater greys it the same way).
 'RenderVKDisplayPaperWhiteNits':('RenderVKDisplayAutoPaperWhite','Set automatically'),
 'RenderVKDisplayPeakNits':('RenderVKDisplayAutoPeak','Set automatically'),
 # ('!' before the controller: greyed while it is OFF.) A sub-row that only matters with its switch on.
 'SlipstreamMMBNavSensitivity':('!SlipstreamMMBNav','Needs middle-mouse camera'),
}

# #703 controls pass (ssnewuiprefscontrols.h decides the control: a slider only for an ordered range
# with no Automatic / Off stop; Automatic, then Off, first; a quality ladder Low -> High). Per list,
# by setting or '@' + control: `labels` the classic choice -> the words Settings shows (the classic
# files keep theirs: the classic window and the status popover read them), `order` the shown labels in
# the order they stand when the rule's own order is not right (a list the classic files run high ->
# low that has no ladder words). Every label named here must be one of the list's classic choices.
CHOICE_VIEWS={
 'RenderVKRTShadowMaskScale':dict(labels={'Three quarter':'Three quarters'},order=['Quarter','Half','Three quarters','Full']),
 'RenderVKGITraceEvery':dict(order=['Every 4th pixel','Every 2nd pixel','Every pixel']),
 'RenderVKProjStochasticAdaptiveSamples':dict(labels={'Same as Rays':'Same as rays per light'}),
 'RenderVKGTAOQuality':dict(labels={'Full':'High','Reduced':'Medium','Minimal':'Low'}),
 'RenderVKMBOITHalfRes':dict(labels={'Full resolution':'Full','Half resolution':'Half'},order=['Automatic','Half','Full']),
 'RenderVKBlendSplitVolumeQuality':dict(labels={'Standard (160x90x64)':'Standard (160 × 90 × 64)','Coarse (112x64x48)':'Coarse (112 × 64 × 48)','Compact (96x54x40)':'Compact (96 × 54 × 40)'},
                                        order=['Compact (96 × 54 × 40)','Coarse (112 × 64 × 48)','Standard (160 × 90 × 64)']),
 'RenderShadowDetail':dict(labels={'None':'Off','Sun/Moon':'Sun and moon','Sun/Moon + Projectors':'Sun, moon and lights'}),
 'RenderReflectionProbeDetail':dict(labels={'Static Only':'Static only','Static+Dynamic':'Static and dynamic','Realtime':'Real time','Raytraced':'Ray traced'}),
 'RenderReflectionProbeLevel':dict(labels={'Manual + terrain':'Manual and terrain'}),
 'RenderHeroProbeResolution':dict(labels={v:v+' px' for v in ('256','512','1024','2048')}),
 'RenderMaxTextureResolution':dict(labels={v:v+' px' for v in ('512','1024','2048')}),
 'RenderAnisotropicLevel':dict(labels={'Disabled':'Off'}),
 'RenderVKTextureCompression':dict(labels={'Max savings':'Maximum savings'}),
 'RenderFSAAType':dict(labels={'Disabled':'Off'}),
 'RenderVKUpscaler':dict(labels={'FSR Custom (RenderVKRenderScale)':'FSR Custom scale','Spatial Custom (RenderVKRenderScale)':'Spatial Custom scale'}),
 'RenderTerrainPBRDetail':dict(labels={'No emissive':'Without emission','No emissive, AO':'Without emission or AO','Colour + roughness':'Colour and roughness'},
                               order=['Colour only','Colour and roughness','Without emission or AO','Without emission','Full']),
 'RenderVKTerrainSmoothDetail':dict(labels={'Normals only':'Low (1 m)'}),
 'LinuxDisplayBackend':dict(labels={'Auto':'Automatic'}),
 'VoiceNoiseSuppressionLevel':dict(labels={'Moderate':'Medium','Max':'Maximum'}),
 'ParcelMediaAutoPlayEnable':dict(order=['Never','Ask','Always']),
 'MediaFirstClickInteract':dict(labels={'Disabled':'Off'}),
 'AFKTimeout':dict(labels={'never':'Never'}),
 'KeepConversationLogTranscripts':dict(order=['No log or transcripts','Log only','Log and transcripts']),
 'InventorySystemFolderIconStyle':dict(labels={'System folders: item icons':'Item icons','System folders: colored folders':'Coloured folders'}),
 'PreferredMaturity':dict(order=['General','General and Moderate','General, Moderate, Adult']),
 'Socks5AuthType':dict(labels={'No Authentication':'None','Username/Password':'Username and password'}),
 'HttpProxyType':dict(labels={'Do not proxy':'Off','Use HTTP Proxy':'HTTP proxy','Use SOCKS 5 Proxy':'SOCKS 5 proxy'}),
 'ScriptDialogLimitations':dict(labels={'One per Object':'One per object','One per Channel':'One per channel','One per Channel for Attachments':'One per channel for attachments',
                                        'One per Channel for HUDs':'One per channel for HUDs'}),
 'TuningFPSStrategy':dict(labels={'Avatars Only':'Avatars only','Avatars and World':'Avatars and world','World Only':'World only'}),
 '@style_list':dict(labels={'Auto':'Automatic'}),
}
# A boolean whose two states are not on and off: a segmented control (its off word, then its on word).
SWITCH_CHOICES={
 'RenderVKAOStandard':('Classic','Standard'),
 'SLStrafeWithAD':('Turn','Strafe'),
 'SlipstreamVRTeleportMove':('Walks','Teleports'),
 'SlipstreamSLTClock24Hour':('12-hour','24-hour'),
}
# A slider whose 0 means "no limit" or "never": a switch, with the slider (from one step up) only while
# it is on; the value the switch turns it on with when nothing was set before.
ZERO_OFF={'RenderFPSLimit':60,'BackgroundFPSLimit':15,'FSKillFeedHoldTime':10}
# A feature's level row (its list is also its switch): the row's name when the feature's own would repeat.
LEVEL_LABELS={'sun-shadows':'Shadows from','projector-shadows':'Method','gi':'Quality','godrays':'Quality','framegen':'Multiplier','upscale':'Mode'}
# Why a feature's switch is greyed when its requirement (feature(requires=...)) is not met.
REQUIRES_WHY={'projector-shadows':'Needs shadows from sun, moon and lights','rt-reflections':'Needs hardware ray tracing',
              'mirrors':'Needs reflection probes','voice-test':'Needs voice chat'}
CHOICE_SOURCES={}

# Specific source actions sit beside their owning source widget. Buttons without
# an owner (imports, backup, whole-group defaults, etc.) remain group commands.
ACTION_OWNERS={
 'panel_preferences_advanced.xml':{'clear_cache':'cache_location','set_cache':'cache_location','default_cache_location':'cache_location','set_sound_cache':'sound_cache_location','default_sound_cache_location':'sound_cache_location'},
 'panel_preferences_chat_general.xml':{'clear_log':'delete_transcripts','log_path_button':'log_path_string'},   # board 10: Clear, "Saved conversations | Delete transcripts... | Clear log..."
 'panel_preferences_chat_alerts.xml':{'choose_accepted_inventory_folder':'AcceptedInventoryDestination'},
 'panel_preferences_chat_autoresponse.xml':{'clear_autoresponse_item':'autoresponse_item'},
 'panel_preferences_building.xml':{'clear_new_prim_item':'new_prim_item','clear_default_script_item':'default_script_item'},
 'panel_preferences_combat.xml':{'kill_feed_preview_btn':'kill_feed_enabled_pref','hit_marker_customize_symbols_btn':'hit_marker_enabled_pref','test_hit_sound_btn':'hit_sound_uuid','test_kill_sound_btn':'kill_sound_uuid','ping_block_btn':'ping_seconds_pref','ping_unblock_btn':'ping_seconds_pref'},
 'panel_preferences_alerts.xml':{'enable_this_popup':'disabled_popups','disable_this_popup':'enabled_popups'},
 'panel_preferences_privacy.xml':{'usage_statistics_preview':'usage_statistics_enabled'},
 'panel_preferences_setup.xml':{'update_check_now':'update_check_enabled'},
 'panel_preferences_controls.xml':{'reset_group':'command_group','restore_defaults':'controls_list'},
 'panel_preferences_skins.xml':{'apply_skin':'skin_list','remove_skin':'skin_list','add_font_btn':'font_set_combo'},
}

# One associated scope per badge: this avoids unverifiable sums in the legacy EMA
# snapshot. Alternative prefixes are runtime alternatives, NOT queue identities.
COSTS=[
 ('RenderQualityPerformance','$graphics-span','Graphics recording span, not isolated quality cost'),
 ('RenderVKSunShadows','c_defer_shadowsun|g_defer_shadowsun','Sun shadow evaluation'),
 ('RenderShadowDetail','c_shadows','Raster shadow work; other shadow stages excluded'),
 ('RenderVKProjectorShadows','c_projshadow','Projector shadow maps'),
 ('RenderVKProjStochasticSamples','c_defer_shadow|g_defer_shadow','Stochastic shadow evaluation; denoise excluded'),
 ('RenderVKDenoiseAtrous','c_defer_shadowmerge|g_defer_shadowmerge','Shadow resolve/merge only'),
 ('RenderVKGI','c_gi_trace|g_gi_trace','GI tracing only; cache/lighting/denoise excluded'),
 ('RenderDeferredSSAO','q_ao|g_rtao_half|g_gtao_half|g_ssao_half','AO envelope or one main AO scope; no child passes added'),
 ('RenderVKPhysicalSky','g_sky','Sky raster only'),
 ('RenderVKVolumetricFog','q_volumetrics|c_vol_light','Volumetrics envelope or lighting scope; other stages excluded'),
 ('RenderVKVolumetricClouds','c_vcloud_march','Cloud ray marching only; history/composite excluded'),
 ('RenderVKVolCloudShadows','c_vcloud_shadow','Cloud shadow work'),
 ('RenderVKParticleFog','c_pfog_march','Particle fog marching only'),
 ('RenderVKGodRays','q_godrays|c_godrays_rt|c_godrays','One god-ray envelope or trace scope; no children added'),
 ('RenderTransparentWater','g_p2_water','Water raster work only'),
 ('RenderReflectionsEnabled','q_probe_rt|pr_rt_light|pr_light','One probe envelope or lighting scope; no derived probe sum'),
 ('RenderVKRTReflections','c_defer_rtrefl_trace|g_defer_rtrefl_trace','Reflection tracing only; other reflection stages excluded'),
 ('RenderVKLightGrid','c_light_grid|g_light_grid','Light grid construction; shared lighting scope'),
 ('RenderScreenSpaceReflections','p_prelude_ssr','Screen-space reflection work'),
 ('RenderVKSSRQuality','c_defer_refl','Screen-space glossy reflection cone filter'),
 ('RenderMirrors','g_mirror','Mirror scope if exported by current renderer'),
 ('RenderVKUpscaler','p_dlsssr|p_dlssrr|p_fsr','One active upscaler scope; copy and sharpening excluded'),
 ('RenderVKDlssRayReconstruction','p_dlssrr','DLSS ray reconstruction scope only'),
 ('RenderVKFrameGen','','No frame-generation duration is exported in the current pass snapshot'),
 ('RenderCASSharpness','p_rcas','Sharpening scope'),
 ('RenderFSAAType','p_aa','Anti-aliasing scope'),
 ('RenderVKMotionBlur','p_mblur','Motion blur resolve only'),
 ('RenderGlow','p_bloom','Bloom scope; cross/combine stages excluded'),
 ('RenderClassicGlow','p_glow','Classic glow scope'),
 ('RenderDynamicExposureEnabled','p_exposure','Exposure reduction scope'),
 ('SlipstreamRenderTonemapType','p_tonemap','Tonemap scope'),
 ('RenderDepthOfField','p_dof','Depth-of-field scope'),
 ('RenderVKCel','c_cel_filter','Cel filter only; mask raster excluded'),
 ('@FxEnabled','p_fx','Post-processing scope'),
 ('RenderMaxPartCount','g_particles|c_particles','One particle scope; alternate phases are not summed'),
 ('RenderVKParticleShadows','g_part_shadow','Particle shadow scope'),
 ('RenderVKWeatherVramTier','g_weather','Weather raster only'),
 ('RenderVKWeatherRainFX','g_weather','Rain streak shading and near-field refraction'),
 ('RenderVKPointShadowMaps','c_projshadow','Point-light cube shadow maps'),
 ('RenderVKSkinSSS','c_defer_sss|g_defer_sss','Skin subsurface vertical filter only; horizontal pass excluded'),
 ('RenderVKClusterLOD','q_cluster_up','Cluster update envelope alone'),
 ('RenderFarClip','q_frontend|g_gbuf_static','Frontend envelope or static-geometry scope; not marginal draw-distance cost'),
 ('RenderVolumeLODFactor','q_frontend|g_gbuf_static','Frontend envelope or static-geometry scope; not isolated object-detail cost'),
 ('RenderAnisotropicLevel','g_gbuf_static','Static-geometry shading scope; not isolated filtering cost'),
]
THRESHOLDS=[(0.1,'blue'),(0.5,'green'),(2.0,'yellow'),(float('inf'),'red')]
NUMERIC={'RenderVKGI','RenderVKGodRays','RenderVKFrameGen','RenderVKProjStochasticAdaptive','RenderQualityPerformance','RenderAnisotropicLevel','RenderMaxTextureResolution','RenderMaxVideoMemoryMB','RenderVKShadowResolution','RenderVKRTShadowMaskScale','RenderVKGIScale','RenderVKGITraceEvery','RenderVKProjStochasticSamples','RenderVKProjStochasticAdaptiveSamples','RenderVKDenoiseAtrous','RenderVKGTAOQuality','RenderVKVolumetricFogQuality','RenderVKVolCloudQuality','RenderVKParticleFogQuality','RenderVKWeatherVramTier','RenderVKWeatherRainFX','RenderVKSSRQuality','RenderReflectionProbeCount','RenderReflectionProbeResolution','RenderHeroProbeResolution','RenderHeroProbeUpdateRate','RenderVKTerrainSmoothDetail','RenderTerrainPBRDetail','RenderVKParticleLowRes','RenderFSAASamples','VoiceNoiseSuppressionLevel'}

# Graphics tabs: one label per setting, in plain words, without the XUI's trailing colons
# or internal-name fallbacks ("Render vk ..."). Keyed by setting.
GRAPHICS_LABELS={
 'RenderAvatarComplexityMode':'Avatar display','IndirectMaxComplexity':'Maximum avatar complexity',
 'IndirectMaxNonImpostors':'Maximum animated avatars','RenderAvatarLODFactor':'Avatar detail',
 'RenderAvatarPhysicsLODFactor':'Avatar physics detail','RenderExposure':'Brightness (exposure)',
 'RenderFarClip':'Draw distance','RenderVKAOStrength':'Ambient occlusion strength',
 'RenderVKHorizonLOD':'Distant region proxies (experimental)','RenderVKHorizonDistance':'Proxy load distance','RenderVKHorizonVramMB':'Proxy VRAM budget','RenderVKHorizonAdaptiveFog':'Adaptive horizon fog (experimental)',
 'RenderVKHorizonTextures':'Compressed proxy textures','RenderVKHorizonFoliage':'Foliage impostors','RenderVKHorizonStatusHud':'Horizon status bar',
 'RenderVKVolumetricFogQuality':'Volumetric fog quality','RenderVKVolCloudQuality':'Cloud quality',
 'RenderVKParticleFogQuality':'Particle fog quality','RenderReflectionProbeResolution':'Reflection probe resolution',
 'RenderReflectionProbeCount':'Maximum reflection probes','RenderHeroProbeResolution':'Mirror resolution',
 'RenderHeroProbeUpdateRate':'Mirror update rate','RenderVKTerrainSmoothDetail':'Smooth terrain detail',
 'RenderAnisotropicLevel':'Anisotropic filtering','RenderLocalLightCount':'Maximum nearby lights',
 'RenderMaxPartCount':'Maximum particles','RenderTerrainLODFactor':'Terrain mesh detail',
 'RenderVolumeLODFactor':'Object detail','RenderTreeLODFactor':'Tree detail','RenderFlexTimeFactor':'Flexible prim detail',
 'RenderTonemapMix':'Tone mapping mix','RenderEnvironmentDynamics':'Environment dynamics',
 'RenderVKCelOutlineWidth':'Cel outline width','RenderMaxTextureResolution':'Maximum texture resolution',
 'RenderMaxVideoMemoryMB':'Maximum video memory','RenderVKMotionBlurShutter':'Shutter time',
 'SLRezFXDuration':'Effect duration','SlipstreamVRSnapTurnDegrees':'Turn step','SlipstreamVRSmoothTurnSpeed':'Smooth turning speed',
 'SlipstreamVREyeHeight':'My standing eye height','SlipstreamVRSmoothTurn':'Smooth turning','SlipstreamVRSafetyGovernor':'Protect against low frame rate',
 'SlipstreamVRWallFreezesMovement':'Thumbsticks pause while the UI wall is open','SlipstreamVRTeleportMove':'Left thumbstick teleports instead of walking','RenderVKDisplayPaperWhiteNits':'UI brightness',
 'RenderVKDisplayPeakNits':'Display peak brightness','RenderVKSkyAltitudeOffset':'Sky altitude offset',
 'RenderVKCelScope':'Cel shading applies to','SLRezFXInEffect':'Rez-in effect (objects appearing)',
 'SLRezFXOutEffect':'De-rez effect (objects disappearing)','RenderVKDisplayAutoPaperWhite':'Automatic UI brightness',
 'RenderVKDisplayAutoPeak':'Automatic peak brightness',
 'RenderVKTranslucentShadows':'Translucent shadows','RenderVKAOMethod':'AO method','RenderVKGIScale':'GI resolution',
 'RenderVKProjStochasticSamples':'Rays per light','RenderVKFrameGenGenerator':'Frame generator',
 'RenderVKPointShadowMaps':'Point light shadows (raster)','RenderVKWeatherRainFX':'Rain effects',
 'RenderVKSSRQuality':'SSR roughness range',
 'RenderVSyncEnable':'Vertical sync','RenderQualityPerformance':'Quality','RenderVKRayTracing':'Hardware ray tracing (RT cores)','RenderFSAAType':'Antialiasing','RenderFSAASamples':'Antialiasing quality',
}
# The VR tab's rows came from one legacy panel section ("Display & frame rate"); sub-headings.
VR_GROUPS={'SlipstreamVRSafetyGovernor':'Frame rate','SlipstreamVRSpaceWarp':'Frame rate',
 'SlipstreamVREyeHeight':'Body','SlipstreamVRShowBody':'Body','SlipstreamVRArmTracking':'Body',
 'SlipstreamVRBodyShare':'Body','SlipstreamVRFlycamFreezePose':'Body'}
def sentence_case(label):
    """'Depth of Field' -> 'Depth of field'; acronyms and mixed-case names (GTAO, ReShade) stay."""
    words=label.split(' ')
    return ' '.join([words[0]]+[w.lower() if len(w)>1 and w[0].isupper() and w[1:].islower() else w for w in words[1:]])
# How a numeric setting's value reads on the slider: (format, suffix). Formats: 'n' number +
# suffix, 'pct' a 0..1 fraction as a percentage, 'x' a multiplier, 'zero' 0 reads as the
# suffix's "Off" text, 'max' the slider's top reads "No limit", 'arc' the avatar complexity
# index (LLAvatarComplexityControls' log scale; the top is "No limit"), 'deg' an angle kept in
# radians shown in whole degrees (the view angle read 1.047197551).
UNITS={
 'RenderFarClip':('n',' m'),'SLNetDrawDistanceMax':('n',' m'),'RenderVKSkyAltitudeOffset':('n',' m'),
 'RenderVKHorizonDistance':('n',' m'),'RenderVKHorizonVramMB':('zero',' MB|Automatic'),
 'RenderHeroProbeDistance':('n',' m'),'SlipstreamVREyeHeight':('n',' m'),
 'RenderFPSLimit':('zero',' FPS|No limit'),'BackgroundFPSLimit':('zero',' FPS|No limit'),
 'RenderVKDisplayPaperWhiteNits':('n',' nits'),'RenderVKDisplayPeakNits':('n',' nits'),
 'RenderAvatarLODFactor':('pct',''),'RenderAvatarPhysicsLODFactor':('pct',''),'RenderVKRTShadowSoftness':('pct',''),
 'SlipstreamVRComfortVignette':('pct',''),'RenderCASSharpness':('pct',''),'RenderTonemapMix':('pct',''),
 'RenderEnvironmentDynamics':('pct',''),'SlipstreamBloomSaturationPreserve':('pct',''),'RenderVKMirrorResScale':('pct',''),
 'RenderVKRenderScale':('pct',''),
 'RenderVolumeLODFactor':('x',''),'RenderTreeLODFactor':('x',''),'RenderTerrainLODFactor':('x',''),'RenderFlexTimeFactor':('x',''),
 'SlipstreamVRWorldScale':('x',''),'RenderExposure':('x',''),'RenderBloomStrength':('x',''),'RenderVKAOStrength':('x',''),
 'RenderVKGodRaysIntensity':('x',''),
 'RenderVKMotionBlurShutter':('n',' s'),'SLRezFXDuration':('n',' s'),
 'SlipstreamVRSnapTurnDegrees':('n','°'),'SlipstreamVRSmoothTurnSpeed':('n','°/s'),
 'RenderLocalLightCount':('n',' lights'),'RenderVKBlendMaxLights':('n',' lights'),'RenderVKProjShadowMax':('n',' shadows'),
 'RenderMaxPartCount':('n',' particles'),'IndirectMaxNonImpostors':('max',' avatars'),'IndirectMaxComplexity':('arc',''),
 'RenderVKCelOutlineWidth':('n',' px'),
 'CameraAngle':('deg',''),
 # #703 controls pass: the unit in the value, not the label ("Lines stay for (s)" -> "Lines stay for", "5 s").
 'NearbyChatConsolePersistTime':('n',' s'),'NearbyChatConsoleFadeTime':('n',' s'),'NearbyChatConsoleMaxLines':('n',' lines'),
 'NearbyToastLifeTime':('n',' s'),'NearbyToastFadingTime':('n',' s'),'GroupSnoozeTime':('dur',''),
 'ChatImagePreviewMaxHeight':('n',' px'),'ChatImageCacheMB':('n',' MB'),'SlipstreamVRAudioGainDb':('n',' dB'),
 'SlipstreamTPSCameraDistance':('n',' m'),'SlipstreamTPSCameraHeight':('n',' m'),'SlipstreamTPSFocusDistance':('n',' m'),
 'SlipstreamTPSCameraSide':('side',''),'SlipstreamTPSShoulderOffset':('side',''),
 'SlipstreamSpeedFovMax':('n','°'),'SlipstreamSpeedFovStartSpeed':('n',' m/s'),'SlipstreamSpeedFovFullSpeed':('n',' m/s'),
 'RightClickOrbitSlopPx':('n',' px'),'FSKillFeedHoldTime':('zero',' s|Never'),'FSKillFeedMaxLines':('n',' lines'),'SLPingSeconds':('n',' s'),
 'CacheSize':('n',' MB'),'SlipstreamSoundCacheSizeMB':('n',' MB'),'SlipstreamGpuTexCacheSizeMB':('n',' MB'),
 'LimitLookAtTargetDistance':('n',' m'),'ThrottleBandwidthKBPS':('n',' kbps'),
 'PrimTextFadeDistance':('n',' m'),'PrimTextFadeRange':('n',' m'),'PrimTextOpacity':('pct',''),'ToolTipDelay':('n',' s'),'ZoomTime':('n',' s'),
 'ChatBubbleOpacity':('pct',''),'ActiveFloaterTransparency':('pct',''),'InactiveFloaterTransparency':('pct',''),'PieMenuOpacity':('pct',''),'PieMenuFade':('pct',''),
 'AudioLevelMaster':('pct',''),'AudioLevelUI':('pct',''),'AudioLevelAmbient':('pct',''),'AudioLevelSFX':('pct',''),'AudioLevelMusic':('pct',''),
 'AudioLevelMedia':('pct',''),'AudioLevelVoice':('pct',''),'AudioLevelMic':('pct',''),'FSADSVignetteStrength':('pct',''),'FSADSZoomFOV':('deg',''),
 'HUDScaleFactor':('x',''),'CameraMaxRoll':('pct',''),'FSFontSizeAdjustment':('n',' pt'),'SlipstreamKeyboardTurnRate':('x',''),'SlipstreamMMBNavSensitivity':('x',''),'CameraOffsetScale':('x',''),
 'SlipstreamNewPrimSizeX':('n',' m'),'SlipstreamNewPrimSizeY':('n',' m'),'SlipstreamNewPrimSizeZ':('n',' m'),
 'AutoTuneImpostorFarAwayDistance':('n',' m'),'AutoTuneRenderFarClipMin':('n',' m'),'TargetFPS':('n',' FPS'),'PerfCaptureSeconds':('n',' s'),
 '@tune_dead_zone':('n','%'),'@tune_outer':('n','%'),'@flycam_speed_factor':('x',''),
}

# Memory hold-backs (ssnewuiholds.h): the fixed words of the Graphics banner, the inline notes
# beside held settings and the Performance page's list. The live parts ({n}, {value}, {budget},
# {heap}, {others}) come from the hold-back registry (llholdbacks.h) and the VRAM figures.
HOLD_TEXT={
 'title_vram':'Saving video memory','title_ram':'Saving system memory','title_mixed':'Saving memory',
 'count_one':'1 feature is running reduced','count_many':'{n} features are running reduced',
 'restoring_only':'restoring features as memory frees',
 'banner_note':'Your settings are unchanged. Each feature comes back on its own when memory frees.',
 'off':'Held off for now','reduced':'Reduced to {value} for now','restoring':'Restoring',
 'reason_vram':'low video memory','reason_ram':'low system memory','reason_alloc':'memory allocation refused',
 'reason_short_vram':'video memory','reason_short_ram':'system memory','reason_short_alloc':'allocation refused',
 'retrying':'retrying',
 'perf_heading':'Running reduced to save memory','perf_since':'for {duration}','perf_restoring':'restoring',
 'perf_note':'Soft limits: saved settings are not changed, and each one is lifted automatically once memory stays free.',
 'squeeze':'Other applications are using about {others} of the card\'s {heap}, so the driver lets Slipstream use {budget}',
 'budget_line':'The driver lets Slipstream use {budget} of the card\'s {heap}',
 'budget_peers':'Slipstream may use {budget} of the card\'s {heap}, shared with {peers} other Slipstream viewer(s)',
 'budget_user':'Your Maximum video memory setting limits Slipstream to {budget} of the card\'s {heap}',
}

def graphics_tidy(rows):
    """Each Graphics setting appears once per tab, under one label.

    The legacy Preferences panel and the advanced graphics floater both carry some settings;
    the second placement stays in the catalog (its original control still exists) but is
    hidden from browsing and search, as are invisible XUI value holders named after their
    setting. Every hidden placement's setting stays reachable through the kept one.
    """
    kept={}
    for row in rows:
        if row['area']!='Graphics & Display':continue
        if row['binding'] in GRAPHICS_LABELS:row['label']=GRAPHICS_LABELS[row['binding']]
        if row['tab']=='VR':row['group']=VR_GROUPS.get(row['binding'],'Comfort and movement')
        row['label']=sentence_case(row['label'].rstrip(':').rstrip())
        # A setting by its key; a command (no setting) by its label: "Reset to recommended
        # settings" came from both the legacy panel and the advanced floater.
        key=(row['tab'],row['binding'] or '@'+row['label'])
        if (row['binding'] or row['kind']=='button') and key in kept:row['hidden']=True
        elif row['binding'] or row['kind']=='button':kept[key]=row
        if row.get('xui_hidden') and row['label']==row['binding']:row['hidden']=True
    seen={}
    for row in rows:
        if row['area']!='Graphics & Display' or row.get('hidden') or row['kind']=='button':continue
        other=seen.setdefault((row['tab'],row['label']),row['binding'] or row['name'])
        if other!=(row['binding'] or row['name']):raise ValueError('Two Graphics settings share the label %r in %s: %s, %s'%(row['label'],row['tab'],other,row['binding']))

# Every generated row outside Graphics, as rule 4.5 asks: the classic label in sentence case and
# without its trailing colon. Names stay capitalised (KEEP_WORDS, KEEP_PHRASES); a label the classic
# files do not give (one made from a setting's name) gets plain words here (LABELS, by setting or
# '@' + control name). Text notes are sentences and are left as written, as is Debug.
KEEP_PHRASES=('Nearby Chat','Look At','Second Life','Bubble Chat','Slipstream Helper')
KEEP_WORDS={'Slipstream','Discord','Linden','Lindens','JavaScript','Javascript','Windows','Contacts','Conversations','People','Mouselook','RLVa','Blender','Esc','Ctrl','Shift','Alt','Enter','Doppler','Moderate','Adult','General'}
ACRONYMS={'im':'IM','ims':'IMs','ui':'UI','hud':'HUD','huds':'HUDs','uuid':'UUID','ooc':'OOC','fps':'FPS','vr':'VR','gif':'GIF'}
LABELS={
 'PlaySoundGroupChatIM':'Group chat · sound','PlaySoundNearbyChatIM':'Nearby chat · sound',
 'FSKeywordColor':'Colour of matching messages','UISndFSKeywordSound':'Keyword alert sound','PlayModeUISndFSKeywordSound':'Play the keyword alert sound',
 'NearbyChatConsoleFadeTime':'Then fade over','NearbyToastFadingTime':'Message cards then fade over',
 'FSModNameStyle':'Moderator name style','FSModTextStyle':'Moderator text style','SlipstreamIgnoreAdHocSessions':'Ignore ad hoc conference sessions',
 'BrowserJavascriptEnabled':'Enable JavaScript','UISndHealthReductionF':'Health reduction sound (female)','UISndHealthReductionM':'Health reduction sound (male)',
 'PlayModeUISndHealthReductionF':'Health reduction sound (female) · playback','PlayModeUISndHealthReductionM':'Health reduction sound (male) · playback',
 'UISndInvalidOp':'Invalid operation sound','PlayModeUISndInvalidOp':'Invalid operation sound · playback',
 'PlaySoundNewConversation':'Sound for a new conversation','PlaySoundIncomingVoiceCall':'Sound for an incoming voice call',
 'PlaySoundTeleportOffer':'Sound for a teleport offer','PlaySoundInventoryOffer':'Sound for an inventory offer','SlipstreamOnlineOfflineToChat':'Also show it in nearby chat',
 '@add_skin':'Add a skin from a .zip file...','@import_fs_skin':'Import a skin from another viewer...',
 '@pie_bg_color':'Pie menu background colour','@socks5_password':'SOCKS 5 password',
}
def tidy_label(label):
    indent=label[:len(label)-len(label.lstrip())]   # a stat's depth in its tree
    label=label.strip()
    while label.endswith(':'):label=label[:-1].rstrip()
    keep={}
    for n,phrase in enumerate(KEEP_PHRASES):
        if phrase in label:token='\x01%d\x01'%n;keep[token]=phrase;label=label.replace(phrase,token)
    words=label.split(' ')
    out=[words[0]]
    for w in words[1:]:
        bare=w.strip('(),.…')
        if bare in KEEP_WORDS or bare=='I' or bare.startswith("I'") or not (len(bare)>1 and bare[0].isupper() and bare[1:].islower()):out.append(w)
        else:out.append(w.replace(bare,bare.lower()))
    label=' '.join(out)
    for token,phrase in keep.items():label=label.replace(token,phrase)
    return indent+label
def generated_words(label):
    """'New incoming imsession sound' style labels made from setting names: acronyms and steps."""
    label=re.sub(r'\bimsession\b','IM session',label,flags=re.I)
    label=re.sub(r'\bconf\b','conference',label)
    label=re.sub(r'\bsim\b','region',label)
    label=re.sub(r'highlight(\d)',lambda m:'highlight '+str(int(m[1])+1),label)
    words=label.split(' ')
    return ' '.join(ACRONYMS.get(w,w) if i or w not in ACRONYMS else ACRONYMS[w] for i,w in enumerate(words))
def tidy_labels(rows):
    for row in rows:
        if row['area']=='Advanced / Debug' or row['kind']=='text':continue
        key=row['binding'] or '@'+row['name']
        if key in LABELS:row['label']=LABELS[key];continue
        if row['area']=='Graphics & Display':continue   # graphics_tidy already did
        if row.get('label_source')=='internal name':row['label']=generated_words(row['label'])
        row['label']=tidy_label(row['label'])
# The Alerts tab: the classic tab's own headings (panel_preferences_chat_alerts.xml and the
# Notifications tab), so its 70 rows are not one unheaded card. Keyed like LABELS.
ALERT_GROUPS={
 'New messages':('NotificationFriendIM','NotificationNonFriendIM','NotificationConferenceIM','NotificationGroupChat','NotificationNearbyChat','NotificationObjectIM',
                 'PlaySoundFriendIM','PlaySoundNonFriendIM','PlaySoundConferenceIM','PlaySoundGroupChatIM','PlaySoundNearbyChatIM','PlaySoundObjectIM',
                 'PlaySoundChatMention','ChatPingOnlyUnfocused','ChatNeverPingNearby','IMFlashOnFriendStatusChange'),
 'Nearby chat overlay':('NearbyChatOverlay','NearbyChatConsole','NearbyToast'),
 'Other notifications':('PlaySoundNewConversation','PlaySoundIncomingVoiceCall','PlaySoundTeleportOffer','PlaySoundInventoryOffer','SlipstreamFlashTaskbarOnOffers',
                        'AutoAcceptNewInventory','AutoAcceptAllInventory','LogReceivedItems','AcceptedInventoryDestination','@accepted_inventory','@choose_accepted_inventory_folder'),
 'Keyword alerts':('FSKeyword','UISndFSKeywordSound','PlayModeUISndFSKeywordSound'),
 'Radar reports in nearby chat':('RadarReportChatRange',),
 'Window title':('FSShowMessageCountInWindowTitle',),
 'Tell me':('NotifyMoneySpend','NotifyMoneyReceived','ChatOnlineNotification','SlipstreamOnlineOfflineToChat'),
 'Pop-ups':('@enabled_popups','@disabled_popups','@enable_this_popup','@disable_this_popup'),
}
def alert_groups(rows):
    for row in rows:
        if row['area']!='Chat & People' or row['tab']!='Alerts':continue
        key=row['binding'] or '@'+row['name']
        for group,prefixes in ALERT_GROUPS.items():
            if any(key.startswith(p) for p in prefixes):row['group']=group;break
def identifier(row):return row['binding'] or '@'+row['name']
def enrich(rows):
    features=[dict(f) for f in FEATURES]
    for key,label,parent,prefix,area,group in PATTERNS:
        if any(r['area']==area and r['binding']==parent for r in rows):
            features.append(dict(key=key,label=label,parent=parent,children=[r['binding'] for r in rows if r['area']==area and r['binding']!=parent and r['binding'].startswith(prefix)],area=area,group=group,requires='',invert=False))
    # Each sound is a feature, with its picker, Play and Reset in one expanded row.
    for row in rows:
        if row['area']=='Audio & Voice' and row['group']=='UI sounds' and row['name'].endswith('_play'):
            stem=row['name'][:-5]
            # The sound's own field by its setting (UISnd...), its Play and Reset buttons by name.
            uuid=next((identifier(r) for r in rows if r['file']==row['file'] and r['name']==stem+'_uuid'),'@'+stem+'_uuid')
            features.append(dict(key='sound-'+stem,label=row['label'].replace(' · playback',''),parent=identifier(row),children=[uuid,'@'+stem+'_preview','@'+stem+'_reset'],area=row['area'],group='UI sounds',requires='',invert=False))
    for row in rows:
        key=identifier(row);row['feature']='';row['action_owner']='';row['numeric']=row['binding'] in NUMERIC
        for f in features:
            if row['area']==f['area'] and (key==f['parent'] or key in f['children']):
                row['feature']=f['key'];row['group']=f['group'] or row['group'];break
        if row['area']=='Graphics & Display':
            if row['group'] in ('Lighting & atmosphere','Lights & shadows','Lighting','Atmosphere','Water','Reflections'):row['tab']='Rendering'
            elif row['group'] in ('Post & upscaling','Post effects','Upscaling','Rez Effects'):row['tab']='Effects'
            elif row['group'] in ('Geometry & terrain','Terrain','Particles','Textures & memory'):row['tab']='World detail'
            elif row['group']=='Avatars':row['tab']='Avatars'
            else:row['tab']='VR' if row['binding'].startswith('SlipstreamVR') else 'Display'
            if row['group']=='Dynamic range':row['tab']='Display'
            if row['binding'] in ('RenderFPSLimit','BackgroundFPSLimit','BackgroundPauseRendering','RenderVSyncEnable'):row['group']='Frame pacing'
        elif row['area']=='Audio & Voice':
            if row['group']=='UI sounds':row['tab']='UI sounds'
            elif row['group'] in ('Voice',):row['tab']='Voice'
            elif row['group'] in ('Spatial audio',):row['tab']='Spatial audio'
            else:row['tab']='Sound'
            if row['group']=='Levels & devices':row['group']='Devices' if 'device' in row['name'] or row['binding'].startswith('SlipstreamVR') else 'Sound options'
            # the mixer: every level and its mute, in one card (its mutes follow their levels below)
            if row['binding'] in ('AudioLevelMaster','AudioLevelUI','AudioLevelAmbient','AudioFlyingWind','AudioLevelSFX','AudioLevelMusic','AudioLevelMedia','AudioLevelVoice'):row['group']='Mixer'
        elif row['area']=='Performance + Statistics':row['tab']='Capture' if row['group']=='Capture' else 'Controls' if row['owner']=='performance' or row['group'] in ('Graphics quick settings','Auto tuning','Nearby avatars','Avatar complexity','HUDs','Lag diagnostics') else 'Metrics'
        else:row['tab']=row['group']
        if row['kind']=='button' and not row['binding']:
            if row['name'].endswith(('_preview','_reset')):
                stem=row['name'].rsplit('_',1)[0];target=next((r for r in rows if r['file']==row['file'] and r['name']==stem+'_uuid'),None)
                if target:row['action_owner']=target['name']
            if row['name']=='unmute_btn':row['action_owner']='mic_volume_slider'
            if row['name']=='sound_emitter_blacklist_btn':row['action_owner']='sound_emitter_blacklist_check'
            row['action_owner']=ACTION_OWNERS.get(row['file'],{}).get(row['name'],row['action_owner'])
    channels={'mute_audio':'System Volume','mute_audio_ui':'UI Volume','mute_audio_ambient':'Wind Volume','mute_audio_sounds':'SFX Volume','mute_audio_music':'Music Volume','mute_audio_media':'Media Volume','mute_audio_voice':'Voice Volume'}
    for row in rows:
        if row['area']=='Audio & Voice' and row['name'] in channels:row['action_owner']=channels[row['name']]
    # Associated actions inherit the destination and feature of their owning control.
    for row in rows:
        if row['action_owner']:
            target=next(r for r in rows if r['file']==row['file'] and r['name']==row['action_owner'])
            for k in ('area','group','tab','feature'):row[k]=target[k]
    # The legacy panel first: its placements are the kept ones.
    graphics_tidy(sorted(rows,key=lambda r:0 if r['file']=='panel_preferences_graphics1.xml' else 1))
    alert_groups(rows)
    tidy_labels(rows)
    # Decision 8: sections, tabs and cards as table 8.1 places them, in their written order.
    import settings_sections
    settings_sections.regroup(rows,features)
    settings_sections.relabel(rows)
    rows[:]=settings_sections.order(rows)
    check_controls(rows)
    return features

def check_controls(rows):
    """The controls pass's tables name real lists and choices; every list's classic choices are kept
    for the CPU fixture, which runs the rule over all of them (kChoiceSources)."""
    CHOICE_SOURCES.clear()
    lists={}
    for row in rows:
        if row['kind'] not in ('combo_box','radio_group') or not row['choices']:continue
        lists.setdefault(identifier(row),row)
    for key,row in lists.items():
        CHOICE_SOURCES[key]=(row['choices'],row['binding'] in NUMERIC)
    known={identifier(r) for r in rows}
    for key,view in CHOICE_VIEWS.items():
        if key not in lists:raise ValueError('CHOICE_VIEWS names no list with classic choices: '+key)
        classic=[c['label'] for c in lists[key]['choices']]
        for source in view.get('labels',{}):
            if source not in classic:raise ValueError('CHOICE_VIEWS %s: no classic choice %r in %r'%(key,source,classic))
        shown=[view.get('labels',{}).get(c,c) for c in classic]
        for label in view.get('order',[]):
            if label not in shown:raise ValueError('CHOICE_VIEWS %s: order names %r, not one of %r'%(key,label,shown))
    for table in (SWITCH_CHOICES,ZERO_OFF,DISABLED_BY):
        for key in table:
            if key not in known:raise ValueError('Controls table names no control: '+key)
    for controller,_ in DISABLED_BY.values():
        if controller.lstrip('!') not in known:raise ValueError('DISABLED_BY controller names no control: '+controller)
    for key in SWITCH_CHOICES:
        if not any(identifier(r)==key and r['kind']=='check_box' for r in rows):raise ValueError('SWITCH_CHOICES must name a check box: '+key)
    for key in ZERO_OFF:
        if not any(r['binding']==key and r['kind']=='slider' for r in rows):raise ValueError('ZERO_OFF must name a slider: '+key)

def header(features):
    import json,math
    q=lambda x:json.dumps(x,ensure_ascii=True)
    out=['// Generated from scripts/ui/settings_layout.py: single dependency/cost mapping source.','#pragma once','namespace ssprefs {','struct FeatureDefinition { const char *id, *label, *parent, *requirements; bool inverted; };','inline const FeatureDefinition kFeatures[] = {']
    for f in features:out.append(' {'+', '.join(q(f[k]) for k in ('key','label','parent','requires'))+', '+str(f['invert']).lower()+'},')
    out+=['};','struct CostDefinition { const char *setting, *passes, *coverage; };','inline const CostDefinition kCosts[] = {']
    for c in COSTS:out.append(' {'+', '.join(map(q,c))+'},')
    out+=['};','struct CostThreshold { double upper; const char* color; };','inline const CostThreshold kCostThresholds[] = {']
    for upper,color in THRESHOLDS:out.append(' {'+('1.e99' if math.isinf(upper) else str(upper))+', '+q(color)+'},')
    out+=['};','struct UnitDefinition { const char *setting, *format, *suffix; };','inline const UnitDefinition kUnits[] = {']
    for setting,(fmt,suffix) in UNITS.items():out.append(' {'+', '.join(map(q,(setting,fmt,suffix)))+'},')
    out+=['};','struct DisabledBy { const char *setting, *controller, *reason; };','inline const DisabledBy kDisabledBy[] = {']
    for setting,(controller,reason) in DISABLED_BY.items():out.append(' {'+', '.join(map(q,(setting,controller,reason)))+'},')
    nl=lambda items:'\n'.join(items)
    out+=['};','// #703 controls pass (ssnewuiprefscontrols.h): a list\'s shown words ("classic\\tshown\\n...") and order (shown labels).','struct ChoiceView { const char *setting, *relabel, *order; };','inline const ChoiceView kChoiceViews[] = {']
    for key,view in CHOICE_VIEWS.items():out.append(' {'+', '.join(map(q,(key,nl(a+'\t'+b for a,b in view.get('labels',{}).items()),nl(view.get('order',[])))))+'},')
    out+=['};','struct SwitchChoice { const char *setting, *off, *on; };','inline const SwitchChoice kSwitchChoices[] = {']
    for key,(off,on) in SWITCH_CHOICES.items():out.append(' {'+', '.join(map(q,(key,off,on)))+'},')
    out+=['};','struct ZeroOff { const char* setting; double on; };','inline const ZeroOff kZeroOff[] = {']
    for key,on in ZERO_OFF.items():out.append(' {'+q(key)+', '+str(on)+'},')
    out+=['};','struct FeatureWords { const char *feature, *level, *requiresWhy; };','inline const FeatureWords kFeatureWords[] = {']
    for key in sorted(set(LEVEL_LABELS)|set(REQUIRES_WHY)):out.append(' {'+', '.join(map(q,(key,LEVEL_LABELS.get(key,''),REQUIRES_WHY.get(key,''))))+'},')
    out+=['};','// Every list\'s classic choices (labels and values, one per line), for the CPU fixture\'s rule check.','struct ChoiceSource { const char *setting, *labels, *values; bool ordered; };','inline const ChoiceSource kChoiceSources[] = {']
    for key,(choices,ordered) in CHOICE_SOURCES.items():out.append(' {'+', '.join(map(q,(key,nl(c['label'] for c in choices),nl(c['value'] for c in choices))))+', '+str(ordered).lower()+'},')
    out+=['};','struct HoldPhrase { const char *key, *text; };','inline const HoldPhrase kHoldPhrases[] = {']
    for key,text in HOLD_TEXT.items():out.append(' {'+', '.join(map(q,(key,text)))+'},')
    import settings_sections
    out+=['};','// The cards that start a page\'s next column (settings_sections.py CARDS, a \'|\' before them).','struct ColumnStart { const char *area, *tab, *card; };','inline const ColumnStart kColumnStarts[] = {']
    for area,tab,card in settings_sections.column_starts():out.append(' {'+', '.join(map(q,(area,tab,card)))+'},')
    out+=['};','} // namespace ssprefs',''];return '\n'.join(out)
