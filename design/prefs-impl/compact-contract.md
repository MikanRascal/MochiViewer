# Settings tabs, dependencies and observed GPU associations

Generated from canonical `scripts/ui/settings_layout.py`. Children retain original enabled/validation rules; added gates only restrict them. `@` names identify original unbound widgets.

## Feature dependencies

| Area / feature | Parent (on unless zero) | Children disabled while off | Additional prerequisite |
| --- | --- | --- | --- |
| Graphics & Display / Shadows | `RenderShadowDetail` | `RenderVKSunShadows`, `RenderVKShadowResolution`, `RenderVKRTShadowMaskScale`, `RenderVKRTShadowSoftness`, `RenderVKTranslucentShadows`, `RenderVKRTShadowMerge` | Original controller rules |
| Graphics & Display / Projector shadows | `RenderVKProjectorShadows` | `RenderVKProjShadowMax` | RenderShadowDetail>1 |
| Graphics & Display / Stochastic projector shadows | `RenderVKProjStochastic` | `RenderVKProjStochasticSamples`, `RenderVKProjStochasticAdaptive`, `RenderVKProjStochasticAdaptiveSamples` | RenderShadowDetail>1;RenderVKProjectorShadows>0;RenderVKRayTracing>0 |
| Graphics & Display / Global illumination | `RenderVKGI` | `RenderVKGIScale`, `RenderVKGITraceEvery` | Original controller rules |
| Graphics & Display / Ambient occlusion | `RenderDeferredSSAO` | `RenderVKAOMethod`, `RenderVKAOStandard`, `RenderVKAOStrength`, `RenderVKGTAOQuality`, `RenderVKSpecularOcclusion` | Original controller rules |
| Graphics & Display / Physical sky | `RenderVKPhysicalSky` | `RenderVKPhysicalNight`, `RenderVKSkyAltitudeOffset` | Original controller rules |
| Graphics & Display / Volumetric fog | `RenderVKVolumetricFog` | `RenderVKVolumetricFogQuality` | Original controller rules |
| Graphics & Display / Volumetric clouds | `RenderVKVolumetricClouds` | `RenderVKVolCloudQuality`, `RenderVKVolCloudShadows` | Original controller rules |
| Graphics & Display / Particle fog | `RenderVKParticleFog` | `RenderVKParticleFogQuality` | Original controller rules |
| Graphics & Display / God rays | `RenderVKGodRays` | `RenderVKGodRaysIntensity` | Original controller rules |
| Graphics & Display / Transparent water | `RenderTransparentWater` | `@WaterEffectsButton` | Original controller rules |
| Graphics & Display / Reflection probes | `RenderReflectionsEnabled` | `RenderReflectionProbeDetail`, `RenderReflectionProbeLevel`, `RenderReflectionProbeCount`, `RenderReflectionProbeResolution`, `RenderVKProbeFormat` | Original controller rules |
| Graphics & Display / Ray-traced reflections | `RenderVKRTReflections` | `RenderVKLightGrid` | RenderVKRayTracing>0 |
| Graphics & Display / Mirrors | `RenderMirrors` | `RenderHeroProbeResolution`, `RenderHeroProbeUpdateRate`, `RenderHeroProbeDistance`, `RenderVKMirrorResScale` | RenderReflectionsEnabled>0 |
| Graphics & Display / HDR display | `RenderVKDisplayHDR` | `RenderVKDisplayPaperWhiteNits`, `RenderVKDisplayAutoPaperWhite`, `RenderVKDisplayPeakNits`, `RenderVKDisplayAutoPeak` | Original controller rules |
| Graphics & Display / Upscaling | `RenderVKUpscaler` | `RenderVKDlssRayReconstruction`, `RenderVKRenderScale`, `RenderCASSharpness` | Original controller rules |
| Graphics & Display / Frame generation | `RenderVKFrameGen` | `RenderVKFrameGenGenerator` | Original controller rules |
| Graphics & Display / Motion blur | `RenderVKMotionBlur` | `RenderVKMotionBlurShutter` | Original controller rules |
| Graphics & Display / Bloom | `RenderGlow` | `RenderBloomStrength`, `RenderBloomThreshold`, `SlipstreamBloomSaturationPreserve`, `SlipstreamBloomHuePreserveHighlights` | Original controller rules |
| Graphics & Display / Depth of field | `RenderDepthOfField` | `RenderDepthOfFieldNearBlur` | Original controller rules |
| Graphics & Display / Cel shading | `RenderVKCel` | `RenderVKCelScope`, `RenderVKCelOutlineWidth` | Original controller rules |
| Graphics & Display / Post-processing presets | `@FxEnabled` | `@FxPresetCombo` | Original controller rules |
| Graphics & Display / Smooth terrain | `RenderVKTerrainSmooth` | `RenderVKTerrainSmoothDetail` | Original controller rules |
| Graphics & Display / Particles | `RenderMaxPartCount` | `RenderVKParticleShadows`, `RenderVKParticleLowRes` | Original controller rules |
| Audio & Voice / Sound | `MuteAudio` (inverted: muted means off) | `AudioLevelMaster`, `AudioLevelUI`, `MuteUI`, `AudioLevelAmbient`, `MuteAmbient`, `AudioFlyingWind`, `AudioLevelSFX`, `MuteSounds`, `AudioLevelMusic`, `MuteMusic`, `AudioLevelMedia`, `MuteMedia`, `AudioLevelVoice`, `MuteVoice` | Original controller rules |
| Audio & Voice / Voice chat | `EnableVoiceChat` | `VoiceNoiseSuppressionLevel`, `VoiceHearEveryoneEqually`, `LipSyncEnabled`, `VoiceEchoCancellation`, `PushToTalkToggle`, `VoiceAutomaticGainControl`, `VoiceVisualizerEnabled`, `VoiceEarLocation` | Original controller rules |
| Audio & Voice / Microphone test | `ShowDeviceSettings` | `VoiceInputAudioDevice`, `VoiceOutputAudioDevice`, `AudioLevelMic`, `@unmute_btn` | EnableVoiceChat>0 |
| Audio & Voice / Streaming media | `AudioStreamingMedia` | `MediaSoundsEarLocation`, `ParcelMediaAutoPlayEnable`, `MediaFirstClickInteract`, `MediaShowOnOthers`, `MediaAutoPlayHuds` | Original controller rules |
| Audio & Voice / Spatial acoustics | `AudioAcoustics` | `AudioAcousticsReverbLevel`, `AudioAcousticsBounce`, `AudioAcousticsEarlyGain`, `AudioAcousticsBoundaryBass`, `AudioAcousticsSnowAbsorb` | Original controller rules |
| Audio & Voice / Parcel speakers | `ParcelAudioSpeakers` | `ParcelAudioSpeakerDoppler`, `ParcelAudioDiffuseReverb`, `ParcelAudioSpeakersOutside` | Original controller rules |
| Audio & Voice / Sound emitter filtering | `SLSoundEmitterBlacklist` | `@sound_emitter_blacklist_btn` | Original controller rules |
| Chat & People / Autoresponse | `SlipstreamAutoresponseEnable` | `SlipstreamAutoresponse`, `FSShowAutorespondInNametag`, `@autoresponse_item` | Original controller rules |
| Chat & People / Response to non-friends | `SlipstreamAutoresponseNotFriendEnable` | `SlipstreamAutoresponseNotFriend` | Original controller rules |
| Chat & People / Away response | `FSSendAwayAvatarResponse` | `FSAwayAvatarResponse` | Original controller rules |
| Network & Cache / Web proxy | `BrowserProxyEnabled` | `BrowserProxyAddress`, `BrowserProxyPort` | Original controller rules |
| Network & Cache / SOCKS proxy | `Socks5ProxyEnabled` | `Socks5ProxyHost`, `Socks5ProxyPort`, `Socks5AuthType`, `@socks5_username`, `@socks5_password` | Original controller rules |
| Network & Cache / Custom connection port | `ConnectionPortEnabled` | `ConnectionPort` | Original controller rules |
| Building & Uploads / Default primitive size | `SlipstreamNewPrimSizeEnabled` | `SlipstreamNewPrimSizeX`, `SlipstreamNewPrimSizeY`, `SlipstreamNewPrimSizeZ` | Original controller rules |
| Network & Cache / GPU-ready texture cache | `SlipstreamGpuTexCache` | `SlipstreamGpuTexCacheSizeMB` | Original controller rules |
| Performance + Statistics / Simplify distant avatars | `AutoTuneImpostorByDistEnabled` | `AutoTuneImpostorFarAwayDistance` | Original controller rules |
| Chat & People / Keyword alerts | `FSKeywordOn` | `FSKeywordInChat`, `FSKeywordInIM`, `FSKeywordSpeakersName`, `FSKeywordCaseSensitive`, `FSKeywordMatchWholeWords`, `FSKeywords`, `FSKeywordChangeColor`, `FSKeywordColor`, `PlayModeUISndFSKeywordSound`, `UISndFSKeywordSound` | Original controller rules |
| Chat & People / Image previews | `ChatImagePreviews` | `ChatImageAutoLoadFriends`, `ChatImageAutoLoadTrusted`, `ChatImageTrustedHosts`, `ChatImageAutoLoadAll`, `ChatImagePreviewsFromObjects`, `ChatImagePreviewMaxHeight`, `ChatImageCacheMB`, `ChatImageAnimate` | Original controller rules |
| Chat & People / Chat commands | `SlipstreamChatCommandEnable` | `SlipstreamChatCommandBareWords`, `SlipstreamChatCommandDrawDistance`, `SlipstreamChatCommandHeight`, `SlipstreamChatCommandGround`, `SlipstreamChatCommandPos`, `SlipstreamChatCommandMapto`, `SlipstreamChatCommandClearNearby`, `SlipstreamChatCommandHoverHeight`, `SlipstreamChatCommandAnimationOverride`, `SlipstreamChatCommandTeleportToName`, `SlipstreamChatCommandOfferTeleport`, `SlipstreamChatCommandKeyToName`, `SlipstreamChatCommandTrackPos`, `SlipstreamChatCommandCopyCamPos`, `SlipstreamChatCommandPasteCamPos`, `SlipstreamChatCommandBandwidth`, `SlipstreamChatCommandMedia`, `SlipstreamChatCommandHome`, `SlipstreamChatCommandSetHome`, `SlipstreamChatCommandTeleportToCam`, `SlipstreamChatCommandCalc`, `SlipstreamChatCommandResyncAnim`, `SlipstreamChatCommandSetChatChannel`, `SlipstreamChatCommandRezPlat`, `SlipstreamChatCommandRezPlatSize`, `SlipstreamChatCommandMusic`, `SlipstreamChatCommandTouch`, `SlipstreamChatCommandSitOn`, `SlipstreamChatCommandStandUp`, `SlipstreamChatCommandHoverOffset`, `SlipstreamChatCommandHoverOffsetUp`, `SlipstreamChatCommandHoverOffsetDown`, `SlipstreamChatCommandHoverOffsetReset` | Original controller rules |
| Camera & Movement / Third-person camera | `SlipstreamTPSCamera` | `SlipstreamTPSCameraMode`, `SlipstreamTPSFaceCamera`, `SlipstreamTPSDynamicCamera`, `SlipstreamTPSRightDragSteers`, `SlipstreamTPSCameraDistance`, `SlipstreamTPSCameraSide`, `SlipstreamTPSCameraHeight`, `SlipstreamTPSFocusDistance`, `SlipstreamTPSShoulderOffset`, `SlipstreamTPSCameraCollision` | Original controller rules |
| Camera & Movement / Speed field of view | `SlipstreamSpeedFov` | `SlipstreamSpeedFovMax`, `SlipstreamSpeedFovStartSpeed`, `SlipstreamSpeedFovFullSpeed`, `SlipstreamSpeedFovMouselook` | Original controller rules |
| Camera & Movement / Hit marker | `FSHitMarkerEnabled` | `FSHitMarkerScale`, `FSHitMarkerScale`, `FSHitMarkerText`, `FSHitMarkerSounds`, `FSHitMarkerHitSound`, `FSHitMarkerKillSound` | Original controller rules |
| Camera & Movement / Kill feed | `FSKillFeedEnabled` | `FSKillFeedMaxLines`, `FSKillFeedHoldTime` | Original controller rules |
| Privacy & Safety / Discord presence | `SlipstreamDiscordEnabled` | `SlipstreamDiscordShowActivity`, `SlipstreamDiscordShowName`, `SlipstreamDiscordShowRegion`, `SlipstreamDiscordShowJoin`, `SlipstreamDiscordHideMatureLocation` | Original controller rules |
| Privacy & Safety / RLVa | `RestrainedLove` |  | Original controller rules |
| Interface / Pie menu | `UsePieMenu` | `PieMenuPopupFontEffect`, `PieMenuOuterRingShade`, `PieMenuOpacity`, `PieMenuFade` | Original controller rules |
| Audio & Voice / Friend online sound | `PlayModeUISndFriendOnline` | `@notif_sound_friend_online_uuid`, `@notif_sound_friend_online_preview`, `@notif_sound_friend_online_reset` | Original controller rules |
| Audio & Voice / Friend offline sound | `PlayModeUISndFriendOffline` | `@notif_sound_friend_offline_uuid`, `@notif_sound_friend_offline_preview`, `@notif_sound_friend_offline_reset` | Original controller rules |
| Audio & Voice / Friendship offer sound | `PlayModeUISndFriendshipOffer` | `@notif_sound_friendship_uuid`, `@notif_sound_friendship_preview`, `@notif_sound_friendship_reset` | Original controller rules |
| Audio & Voice / Group invitation sound | `PlayModeUISndGroupInvitation` | `@notif_sound_group_invite_uuid`, `@notif_sound_group_invite_preview`, `@notif_sound_group_invite_reset` | Original controller rules |
| Audio & Voice / Group notice sound | `PlayModeUISndGroupNotice` | `@notif_sound_group_notice_uuid`, `@notif_sound_group_notice_preview`, `@notif_sound_group_notice_reset` | Original controller rules |
| Audio & Voice / Snapshot sound | `PlayModeUISndSnapshot` | `@snapshot_sound_shutter_uuid`, `@snapshot_sound_shutter_preview`, `@snapshot_sound_shutter_reset` | Original controller rules |
| Audio & Voice / Pie menu appear sound | `PlayModeUISndPieMenuAppear` | `@pie_sound_appear_uuid`, `@pie_sound_appear_preview`, `@pie_sound_appear_reset` | Original controller rules |
| Audio & Voice / Pie menu hide sound | `PlayModeUISndPieMenuHide` | `@pie_sound_hide_uuid`, `@pie_sound_hide_preview`, `@pie_sound_hide_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight0 sound | `PlayModeUISndPieMenuSliceHighlight0` | `@pie_sound_slice0_uuid`, `@pie_sound_slice0_preview`, `@pie_sound_slice0_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight1 sound | `PlayModeUISndPieMenuSliceHighlight1` | `@pie_sound_slice1_uuid`, `@pie_sound_slice1_preview`, `@pie_sound_slice1_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight2 sound | `PlayModeUISndPieMenuSliceHighlight2` | `@pie_sound_slice2_uuid`, `@pie_sound_slice2_preview`, `@pie_sound_slice2_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight3 sound | `PlayModeUISndPieMenuSliceHighlight3` | `@pie_sound_slice3_uuid`, `@pie_sound_slice3_preview`, `@pie_sound_slice3_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight4 sound | `PlayModeUISndPieMenuSliceHighlight4` | `@pie_sound_slice4_uuid`, `@pie_sound_slice4_preview`, `@pie_sound_slice4_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight5 sound | `PlayModeUISndPieMenuSliceHighlight5` | `@pie_sound_slice5_uuid`, `@pie_sound_slice5_preview`, `@pie_sound_slice5_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight6 sound | `PlayModeUISndPieMenuSliceHighlight6` | `@pie_sound_slice6_uuid`, `@pie_sound_slice6_preview`, `@pie_sound_slice6_reset` | Original controller rules |
| Audio & Voice / Pie menu slice highlight7 sound | `PlayModeUISndPieMenuSliceHighlight7` | `@pie_sound_slice7_uuid`, `@pie_sound_slice7_preview`, `@pie_sound_slice7_reset` | Original controller rules |
| Audio & Voice / Money change up sound | `PlayModeUISndMoneyChangeUp` | `@ui_sound_money_up_uuid`, `@ui_sound_money_up_preview`, `@ui_sound_money_up_reset` | Original controller rules |
| Audio & Voice / Money change down sound | `PlayModeUISndMoneyChangeDown` | `@ui_sound_money_down_uuid`, `@ui_sound_money_down_preview`, `@ui_sound_money_down_reset` | Original controller rules |
| Audio & Voice / Object create sound | `PlayModeUISndObjectCreate` | `@ui_sound_object_create_uuid`, `@ui_sound_object_create_preview`, `@ui_sound_object_create_reset` | Original controller rules |
| Audio & Voice / Object rez in sound | `PlayModeUISndObjectRezIn` | `@ui_sound_object_rez_uuid`, `@ui_sound_object_rez_preview`, `@ui_sound_object_rez_reset` | Original controller rules |
| Audio & Voice / Object rez out sound | `PlayModeUISndObjectRezOut` | `@ui_sound_object_take_uuid`, `@ui_sound_object_take_preview`, `@ui_sound_object_take_reset` | Original controller rules |
| Audio & Voice / Teleport | `PlayTeleportSound` | `@ui_sound_teleport_uuid`, `@ui_sound_teleport_preview`, `@ui_sound_teleport_reset` | Original controller rules |
| Audio & Voice / Window open sound | `PlayModeUISndWindowOpen` | `@ui_sound_window_open_uuid`, `@ui_sound_window_open_preview`, `@ui_sound_window_open_reset` | Original controller rules |
| Audio & Voice / Window close sound | `PlayModeUISndWindowClose` | `@ui_sound_window_close_uuid`, `@ui_sound_window_close_preview`, `@ui_sound_window_close_reset` | Original controller rules |
| Audio & Voice / Click sound | `PlayModeUISndClick` | `@ui_sound_click_uuid`, `@ui_sound_click_preview`, `@ui_sound_click_reset` | Original controller rules |
| Audio & Voice / Click release sound | `PlayModeUISndClickRelease` | `@ui_sound_click_release_uuid`, `@ui_sound_click_release_preview`, `@ui_sound_click_release_reset` | Original controller rules |
| Audio & Voice / Start im sound | `PlayModeUISndStartIM` | `@ui_sound_start_im_uuid`, `@ui_sound_start_im_preview`, `@ui_sound_start_im_reset` | Original controller rules |
| Audio & Voice / Bad keystroke sound | `PlayModeUISndBadKeystroke` | `@ui_sound_bad_key_uuid`, `@ui_sound_bad_key_preview`, `@ui_sound_bad_key_reset` | Original controller rules |
| Audio & Voice / Invalid op sound | `PlayModeUISndInvalidOp` | `@ui_sound_invalid_op_uuid`, `@ui_sound_invalid_op_preview`, `@ui_sound_invalid_op_reset` | Original controller rules |
| Audio & Voice / Alert sound | `PlayModeUISndAlert` | `@ui_sound_alert_uuid`, `@ui_sound_alert_preview`, `@ui_sound_alert_reset` | Original controller rules |
| Audio & Voice / Restart sound | `PlayModeUISndRestart` | `@ui_sound_restart_uuid`, `@ui_sound_restart_preview`, `@ui_sound_restart_reset` | Original controller rules |
| Audio & Voice / Ping | `SLPingSound` | `@ui_sound_ping_uuid`, `@ui_sound_ping_preview`, `@ui_sound_ping_reset` | Original controller rules |
| Audio & Voice / Typing | `PlayTypingSound` | `@ui_sound_typing_uuid`, `@ui_sound_typing_preview`, `@ui_sound_typing_reset` | Original controller rules |
| Audio & Voice / Health reduction f sound | `PlayModeUISndHealthReductionF` | `@ui_sound_hurt_female_uuid`, `@ui_sound_hurt_female_preview`, `@ui_sound_hurt_female_reset` | Original controller rules |
| Audio & Voice / Health reduction m sound | `PlayModeUISndHealthReductionM` | `@ui_sound_hurt_male_uuid`, `@ui_sound_hurt_male_preview`, `@ui_sound_hurt_male_reset` | Original controller rules |
| Audio & Voice / Radar chat enter sound | `PlayModeUISndRadarChatEnter` | `@ui_sound_radar_chat_enter_uuid`, `@ui_sound_radar_chat_enter_preview`, `@ui_sound_radar_chat_enter_reset` | Original controller rules |
| Audio & Voice / Radar chat leave sound | `PlayModeUISndRadarChatLeave` | `@ui_sound_radar_chat_leave_uuid`, `@ui_sound_radar_chat_leave_preview`, `@ui_sound_radar_chat_leave_reset` | Original controller rules |
| Audio & Voice / Radar draw enter sound | `PlayModeUISndRadarDrawEnter` | `@ui_sound_radar_draw_enter_uuid`, `@ui_sound_radar_draw_enter_preview`, `@ui_sound_radar_draw_enter_reset` | Original controller rules |
| Audio & Voice / Radar draw leave sound | `PlayModeUISndRadarDrawLeave` | `@ui_sound_radar_draw_leave_uuid`, `@ui_sound_radar_draw_leave_preview`, `@ui_sound_radar_draw_leave_reset` | Original controller rules |
| Audio & Voice / Radar sim enter sound | `PlayModeUISndRadarSimEnter` | `@ui_sound_radar_sim_enter_uuid`, `@ui_sound_radar_sim_enter_preview`, `@ui_sound_radar_sim_enter_reset` | Original controller rules |
| Audio & Voice / Radar sim leave sound | `PlayModeUISndRadarSimLeave` | `@ui_sound_radar_sim_leave_uuid`, `@ui_sound_radar_sim_leave_preview`, `@ui_sound_radar_sim_leave_reset` | Original controller rules |
| Audio & Voice / Radar age alert sound | `PlayModeUISndRadarAgeAlert` | `@ui_sound_radar_age_uuid`, `@ui_sound_radar_age_preview`, `@ui_sound_radar_age_reset` | Original controller rules |

## Observed scope associations

Each badge selects **one** observed scope; `or` separates fallback spellings/scopes, never sums. The legacy recorder does not export frame identities, per-pass age or completeness. Badges are partial work observations, not marginal setting cost or critical-path frame impact. Hover names the chosen scope and actual runtime queue. No envelope/child/async sums.

| Setting | One existing scope, in fallback order | Coverage |
| --- | --- | --- |
| `RenderQualityPerformance` | `$graphics-span` | Graphics recording span, not isolated quality cost |
| `RenderVKSunShadows` | `c_defer_shadowsun` or `g_defer_shadowsun` | Sun shadow evaluation |
| `RenderShadowDetail` | `c_shadows` | Raster shadow work; other shadow stages excluded |
| `RenderVKProjectorShadows` | `c_projshadow` | Projector shadow maps |
| `RenderVKProjStochastic` | `c_defer_shadow` or `g_defer_shadow` | Stochastic shadow evaluation; denoise excluded |
| `RenderVKDenoiseAtrous` | `c_defer_shadowmerge` or `g_defer_shadowmerge` | Shadow resolve/merge only |
| `RenderVKGI` | `c_gi_trace` or `g_gi_trace` | GI tracing only; cache/lighting/denoise excluded |
| `RenderDeferredSSAO` | `q_ao` or `g_rtao_half` or `g_gtao_half` or `g_ssao_half` | AO envelope or one main AO scope; no child passes added |
| `RenderVKPhysicalSky` | `g_sky` | Sky raster only |
| `RenderVKVolumetricFog` | `q_volumetrics` or `c_vol_light` | Volumetrics envelope or lighting scope; other stages excluded |
| `RenderVKVolumetricClouds` | `c_vcloud_march` | Cloud ray marching only; history/composite excluded |
| `RenderVKVolCloudShadows` | `c_vcloud_shadow` | Cloud shadow work |
| `RenderVKParticleFog` | `c_pfog_march` | Particle fog marching only |
| `RenderVKGodRays` | `q_godrays` or `c_godrays_rt` or `c_godrays` | One god-ray envelope or trace scope; no children added |
| `RenderTransparentWater` | `g_p2_water` | Water raster work only |
| `RenderReflectionsEnabled` | `q_probe_rt` or `pr_rt_light` or `pr_light` | One probe envelope or lighting scope; no derived probe sum |
| `RenderVKRTReflections` | `c_defer_rtrefl_trace` or `g_defer_rtrefl_trace` | Reflection tracing only; other reflection stages excluded |
| `RenderVKLightGrid` | `c_light_grid` or `g_light_grid` | Light grid construction; shared lighting scope |
| `RenderScreenSpaceReflections` | `p_prelude_ssr` | Screen-space reflection work |
| `RenderMirrors` | `g_mirror` | Mirror scope if exported by current renderer |
| `RenderVKUpscaler` | `p_dlsssr` or `p_dlssrr` or `p_fsr` | One active upscaler scope; copy and sharpening excluded |
| `RenderVKDlssRayReconstruction` | `p_dlssrr` | DLSS ray reconstruction scope only |
| `RenderVKFrameGen` | Unavailable: no exported duration | No frame-generation duration is exported in the current pass snapshot |
| `RenderCASSharpness` | `p_rcas` | Sharpening scope |
| `RenderFSAAType` | `p_aa` | Anti-aliasing scope |
| `RenderVKMotionBlur` | `p_mblur` | Motion blur resolve only |
| `RenderGlow` | `p_bloom` | Bloom scope; cross/combine stages excluded |
| `RenderClassicGlow` | `p_glow` | Classic glow scope |
| `RenderDynamicExposureEnabled` | `p_exposure` | Exposure reduction scope |
| `SlipstreamRenderTonemapType` | `p_tonemap` | Tonemap scope |
| `RenderDepthOfField` | `p_dof` | Depth-of-field scope |
| `RenderVKCel` | `c_cel_filter` | Cel filter only; mask raster excluded |
| `@FxEnabled` | `p_fx` | Post-processing scope |
| `RenderMaxPartCount` | `g_particles` or `c_particles` | One particle scope; alternate phases are not summed |
| `RenderVKParticleShadows` | `g_part_shadow` | Particle shadow scope |
| `RenderVKWeatherVramTier` | `g_weather` | Weather raster only |
| `RenderVKSkinSSS` | `c_defer_sss` or `g_defer_sss` | Skin subsurface vertical filter only; horizontal pass excluded |
| `RenderVKClusterLOD` | `q_cluster_up` | Cluster update envelope alone |
| `RenderFarClip` | `q_frontend` or `g_gbuf_static` | Frontend envelope or static-geometry scope; not marginal draw-distance cost |
| `RenderVolumeLODFactor` | `q_frontend` or `g_gbuf_static` | Frontend envelope or static-geometry scope; not isolated object-detail cost |
| `RenderAnisotropicLevel` | `g_gbuf_static` | Static-geometry shading scope; not isolated filtering cost |

Thresholds: blue `<0.1 ms`; green `0.1–0.5 ms` inclusive; yellow `>0.5–2 ms`; red `>2 ms`. Feature off shows `off`; absent/stopped/raw/stale/ambiguous timers show `-`. Measured zero remains numeric. All thresholds are in the canonical table.

Boundary IDs (`pass1/pass2`, `c_cull`, `g_passes`) and derived sums are excluded by the CPU/source guard. Where `q_*` envelope IDs are not exported by the current recorder, a named duration fallback is used only if listed; otherwise the badge remains unavailable. Frame generation has no exported duration in the current pass snapshot. No new GPU queries or instrumentation are added.

## Source tab collections

| Area | Tabs |
| --- | --- |
| Interface | Language & interface, Colors, Skins |
| Privacy & Safety | Privacy & sharing, RLVa, Safety |
| Chat & People | Conversation layout, Alerts, Chat bar, Groups, Images, Commands, Reject, Autoresponse |
| Camera & Movement | Movement, Camera, Combat, Key bindings, Game controllers |
| Graphics & Display | Display, Rendering, Avatars, Effects, VR, World detail |
| Audio & Voice | Sound, Voice, UI sounds, Spatial audio |
| Building & Uploads | Building defaults, Uploads |
| Network & Cache | Connection & proxy, Caches |
| Advanced & Updates | Updates, Diagnostics & advanced |
| Performance + Statistics | Controls, Capture, Metrics |
| About | Version and system, Credits, Licences |
| Advanced / Debug | Internal settings |
| Logs & Reports | Report a problem, My reports and follow-up, Payload preview, Usage statistics |

## Inline source actions

| Source file | Original action | Owning original widget |
| --- | --- | --- |
| `panel_preferences_sound_general.xml` | `mute_audio_ui` | `UI Volume` |
| `panel_preferences_sound_general.xml` | `mute_audio_ambient` | `Wind Volume` |
| `panel_preferences_sound_general.xml` | `mute_audio_sounds` | `SFX Volume` |
| `panel_preferences_sound_general.xml` | `mute_audio_music` | `Music Volume` |
| `panel_preferences_sound_general.xml` | `mute_audio_media` | `Media Volume` |
| `panel_preferences_sound_general.xml` | `mute_audio_voice` | `Voice Volume` |
| `panel_preferences_sound_general.xml` | `sound_emitter_blacklist_btn` | `sound_emitter_blacklist_check` |
| `panel_sound_devices.xml` | `unmute_btn` | `mic_volume_slider` |
| `panel_preferences_sound_ui.xml` | `notif_sound_im_preview` | `notif_sound_im_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_im_reset` | `notif_sound_im_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_group_preview` | `notif_sound_group_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_group_reset` | `notif_sound_group_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_conference_preview` | `notif_sound_conference_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_conference_reset` | `notif_sound_conference_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_nearby_preview` | `notif_sound_nearby_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_nearby_reset` | `notif_sound_nearby_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_object_preview` | `notif_sound_object_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_object_reset` | `notif_sound_object_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_mention_preview` | `notif_sound_mention_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_mention_reset` | `notif_sound_mention_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_call_preview` | `notif_sound_call_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_call_reset` | `notif_sound_call_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_teleport_preview` | `notif_sound_teleport_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_teleport_reset` | `notif_sound_teleport_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_inventory_preview` | `notif_sound_inventory_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_inventory_reset` | `notif_sound_inventory_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_friend_online_preview` | `notif_sound_friend_online_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_friend_online_reset` | `notif_sound_friend_online_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_friend_offline_preview` | `notif_sound_friend_offline_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_friend_offline_reset` | `notif_sound_friend_offline_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_friendship_preview` | `notif_sound_friendship_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_friendship_reset` | `notif_sound_friendship_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_group_invite_preview` | `notif_sound_group_invite_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_group_invite_reset` | `notif_sound_group_invite_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_group_notice_preview` | `notif_sound_group_notice_uuid` |
| `panel_preferences_sound_ui.xml` | `notif_sound_group_notice_reset` | `notif_sound_group_notice_uuid` |
| `panel_preferences_sound_ui.xml` | `snapshot_sound_shutter_preview` | `snapshot_sound_shutter_uuid` |
| `panel_preferences_sound_ui.xml` | `snapshot_sound_shutter_reset` | `snapshot_sound_shutter_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_appear_preview` | `pie_sound_appear_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_appear_reset` | `pie_sound_appear_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_hide_preview` | `pie_sound_hide_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_hide_reset` | `pie_sound_hide_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice0_preview` | `pie_sound_slice0_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice0_reset` | `pie_sound_slice0_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice1_preview` | `pie_sound_slice1_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice1_reset` | `pie_sound_slice1_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice2_preview` | `pie_sound_slice2_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice2_reset` | `pie_sound_slice2_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice3_preview` | `pie_sound_slice3_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice3_reset` | `pie_sound_slice3_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice4_preview` | `pie_sound_slice4_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice4_reset` | `pie_sound_slice4_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice5_preview` | `pie_sound_slice5_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice5_reset` | `pie_sound_slice5_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice6_preview` | `pie_sound_slice6_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice6_reset` | `pie_sound_slice6_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice7_preview` | `pie_sound_slice7_uuid` |
| `panel_preferences_sound_ui.xml` | `pie_sound_slice7_reset` | `pie_sound_slice7_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_money_up_preview` | `ui_sound_money_up_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_money_up_reset` | `ui_sound_money_up_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_money_down_preview` | `ui_sound_money_down_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_money_down_reset` | `ui_sound_money_down_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_object_create_preview` | `ui_sound_object_create_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_object_create_reset` | `ui_sound_object_create_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_object_rez_preview` | `ui_sound_object_rez_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_object_rez_reset` | `ui_sound_object_rez_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_object_take_preview` | `ui_sound_object_take_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_object_take_reset` | `ui_sound_object_take_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_teleport_preview` | `ui_sound_teleport_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_teleport_reset` | `ui_sound_teleport_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_window_open_preview` | `ui_sound_window_open_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_window_open_reset` | `ui_sound_window_open_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_window_close_preview` | `ui_sound_window_close_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_window_close_reset` | `ui_sound_window_close_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_click_preview` | `ui_sound_click_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_click_reset` | `ui_sound_click_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_click_release_preview` | `ui_sound_click_release_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_click_release_reset` | `ui_sound_click_release_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_start_im_preview` | `ui_sound_start_im_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_start_im_reset` | `ui_sound_start_im_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_bad_key_preview` | `ui_sound_bad_key_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_bad_key_reset` | `ui_sound_bad_key_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_invalid_op_preview` | `ui_sound_invalid_op_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_invalid_op_reset` | `ui_sound_invalid_op_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_alert_preview` | `ui_sound_alert_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_alert_reset` | `ui_sound_alert_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_restart_preview` | `ui_sound_restart_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_restart_reset` | `ui_sound_restart_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_ping_preview` | `ui_sound_ping_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_ping_reset` | `ui_sound_ping_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_typing_preview` | `ui_sound_typing_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_typing_reset` | `ui_sound_typing_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_hurt_female_preview` | `ui_sound_hurt_female_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_hurt_female_reset` | `ui_sound_hurt_female_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_hurt_male_preview` | `ui_sound_hurt_male_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_hurt_male_reset` | `ui_sound_hurt_male_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_chat_enter_preview` | `ui_sound_radar_chat_enter_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_chat_enter_reset` | `ui_sound_radar_chat_enter_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_chat_leave_preview` | `ui_sound_radar_chat_leave_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_chat_leave_reset` | `ui_sound_radar_chat_leave_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_draw_enter_preview` | `ui_sound_radar_draw_enter_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_draw_enter_reset` | `ui_sound_radar_draw_enter_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_draw_leave_preview` | `ui_sound_radar_draw_leave_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_draw_leave_reset` | `ui_sound_radar_draw_leave_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_sim_enter_preview` | `ui_sound_radar_sim_enter_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_sim_enter_reset` | `ui_sound_radar_sim_enter_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_sim_leave_preview` | `ui_sound_radar_sim_leave_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_sim_leave_reset` | `ui_sound_radar_sim_leave_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_age_preview` | `ui_sound_radar_age_uuid` |
| `panel_preferences_sound_ui.xml` | `ui_sound_radar_age_reset` | `ui_sound_radar_age_uuid` |
| `panel_preferences_chat_general.xml` | `clear_log` | `conversation_log_combo` |
| `panel_preferences_chat_general.xml` | `delete_transcripts` | `conversation_log_combo` |
| `panel_preferences_chat_general.xml` | `log_path_button` | `log_path_string` |
| `panel_preferences_chat_alerts.xml` | `choose_accepted_inventory_folder` | `AcceptedInventoryDestination` |
| `panel_preferences_chat_autoresponse.xml` | `clear_autoresponse_item` | `autoresponse_item` |
| `panel_preferences_combat.xml` | `kill_feed_preview_btn` | `kill_feed_enabled_pref` |
| `panel_preferences_combat.xml` | `hit_marker_customize_symbols_btn` | `hit_marker_enabled_pref` |
| `panel_preferences_combat.xml` | `test_hit_sound_btn` | `hit_sound_uuid` |
| `panel_preferences_combat.xml` | `test_kill_sound_btn` | `kill_sound_uuid` |
| `panel_preferences_combat.xml` | `ping_block_btn` | `ping_seconds_pref` |
| `panel_preferences_combat.xml` | `ping_unblock_btn` | `ping_seconds_pref` |
| `panel_preferences_building.xml` | `clear_new_prim_item` | `new_prim_item` |
| `panel_preferences_building.xml` | `clear_default_script_item` | `default_script_item` |
| `panel_preferences_alerts.xml` | `enable_this_popup` | `disabled_popups` |
| `panel_preferences_alerts.xml` | `disable_this_popup` | `enabled_popups` |
| `panel_preferences_privacy.xml` | `usage_statistics_preview` | `usage_statistics_enabled` |
| `panel_preferences_setup.xml` | `update_check_now` | `update_check_enabled` |
| `panel_preferences_controls.xml` | `reset_group` | `command_group` |
| `panel_preferences_controls.xml` | `restore_defaults` | `controls_list` |
| `panel_preferences_skins.xml` | `apply_skin` | `skin_list` |
| `panel_preferences_skins.xml` | `remove_skin` | `skin_list` |
| `panel_preferences_skins.xml` | `add_font_btn` | `font_set_combo` |
| `panel_preferences_advanced.xml` | `clear_cache` | `cache_location` |
| `panel_preferences_advanced.xml` | `set_cache` | `cache_location` |
| `panel_preferences_advanced.xml` | `default_cache_location` | `cache_location` |
| `panel_preferences_advanced.xml` | `set_sound_cache` | `sound_cache_location` |
| `panel_preferences_advanced.xml` | `default_sound_cache_location` | `sound_cache_location` |
