' The example table's rules, written with GLF (https://mpcarr.github.io/vpx-glf).
'
' The table's script loads this file and calls ConfigureGlfDevices from Table1_Init.
' Nothing here draws or plays anything. A rule names a slide or a sound, and
' media-controller/main.js draws the slide and plays the sound of that name.
'
'                    score     bonus
'   spinner            100        25   one more spin toward the jackpot; the
'                                      count stays with the player
'   25 spins         5,000             jackpot, and the count starts again
'   bumper              50        50   the table's script posts bumper_hit
'   slingshot           10        10
'   saucer           1,000       500   holds the ball and starts video mode,
'                                      a jumping game on the small display
'   jump in the game   500
'
' The bonus is added to the score at the end of each ball, on its own screen,
' before the next ball is served.

Sub ConfigureGlfDevices()
	ConfigurePlunger
	ConfigureFlippers
	ConfigureSlingshots
	ConfigureSaucer
	ConfigureSounds
	CreateBackboxLights
	CreateAttractMode
	CreateMusicMode
	CreateBaseMode
	CreateVideoMode
	CreateBonusMode
	Glf_SetInitialPlayerVar "spins", 0
	Glf_SetInitialPlayerVar "bonus", 0
End Sub

'--------------------------------------------------------------------------
' Devices: what is on the playfield. The callbacks are in the table's script
' and play the mechanical sounds.
'--------------------------------------------------------------------------

Sub ConfigurePlunger()
	With CreateGlfBallDevice("plunger")
		.BallSwitches = Array("s_plunger")
		.DefaultDevice = True
		.MechanicalEject = True
	End With
End Sub

Sub ConfigureFlippers()
	With CreateGlfFlipper("left")
		.Switch = "s_left_flipper"
		.ActionCallback = "LeftFlipperAction"
	End With
	With CreateGlfFlipper("right")
		.Switch = "s_right_flipper"
		.ActionCallback = "RightFlipperAction"
	End With
End Sub

Sub ConfigureSlingshots()
	With CreateGlfAutoFireDevice("left_sling")
		.Switch = "s_left_sling"
		.ActionCallback = "LeftSlingshotAction"
		.DisabledCallback = "LeftSlingshotDisabled"
		.EnabledCallback = "LeftSlingshotEnabled"
	End With
	With CreateGlfAutoFireDevice("right_sling")
		.Switch = "s_right_sling"
		.ActionCallback = "RightSlingshotAction"
		.DisabledCallback = "RightSlingshotDisabled"
		.EnabledCallback = "RightSlingshotEnabled"
	End With
End Sub

'--------------------------------------------------------------------------
' The saucer. A ball that comes back within EjectTimeout of the kick counts
' as a kick that failed: it is kicked again and is not held. One second is
' long enough for the ball to leave and too short for a shot to return.
'--------------------------------------------------------------------------

Sub ConfigureSaucer()
	With CreateGlfBallDevice("saucer")
		.BallSwitches = Array("s_saucer")
		.EjectCallback = "SaucerEject"
		.EjectTimeout = 1000
	End With
End Sub

'--------------------------------------------------------------------------
' Sounds. A bus of type "bcp" sends its sounds to the media controller
' instead of playing them in Visual Pinball. Each sound here has the same name in the
' sounds list of main.js.
'--------------------------------------------------------------------------

Sub ConfigureSounds()
	With CreateGlfSoundBus("music")
		.SystemType = "bcp"
	End With
	With CreateGlfSoundBus("sfx")
		.SystemType = "bcp"
	End With
	With CreateGlfSoundBus("voice")
		.SystemType = "bcp"
	End With
	With CreateGlfSound("music")
		.File = "music"
		.Bus = "music"
	End With
	With CreateGlfSound("start")
		.File = "start"
		.Bus = "sfx"
	End With
	With CreateGlfSound("spinner")
		.File = "spinner"
		.Bus = "sfx"
	End With
	With CreateGlfSound("jackpot")
		.File = "jackpot"
		.Bus = "voice"
	End With
	With CreateGlfSound("bonus")
		.File = "bonus"
		.Bus = "sfx"
	End With
End Sub

'--------------------------------------------------------------------------
' The lamp behind the backglass, l_backbox, flickers on when the media
' controller has finished its boot screen and posts media_ready. The table's
' script makes the backglass as bright as that lamp. The show "backglass_flash" blinks
' it twice; video mode plays it when the mini game starts.
'--------------------------------------------------------------------------

Sub CreateBackboxLights()
	With CreateGlfShow("flicker_on")
		With .AddStep(Null, Null, .16)
			.Lights = Array("(lights)|37|(color)")
		End With
		With .AddStep(Null, Null, .16)
			.Lights = Array("(lights)|100|(color)")
		End With
		With .AddStep(Null, Null, .16)
			.Lights = Array("(lights)|24|(color)")
		End With
		With .AddStep(Null, Null, .16)
			.Lights = Array("(lights)|100|(color)")
		End With
		With .AddStep(Null, Null, .16)
			.Lights = Array("(lights)|70|(color)")
		End With
		With .AddStep(Null, Null, -1)
			.Lights = Array("(lights)|100|(color)")
		End With
	End With
	With CreateGlfShow("backglass_flash")
		With .AddStep(Null, Null, .4)
			.Lights = Array("(lights)|8|(color)")
		End With
		With .AddStep(Null, Null, .4)
			.Lights = Array("(lights)|100|(color)")
		End With
	End With
	With CreateGlfMode("backbox", 10)
		.StartEvents = Array("media_ready")
		With .ShowPlayer()
			With .EventName("mode_backbox_started")
				.Key = "backbox_lights"
				.Show = "flicker_on"
				.Loops = 0
				With .Tokens()
					.Add "lights", "l_backbox"
					.Add "color", "ffffff"
				End With
			End With
		End With
	End With
End Sub

'--------------------------------------------------------------------------
' Attract: runs between games and shows the slide "attract".
' A slide belongs to the mode that played it and leaves when the mode stops.
'--------------------------------------------------------------------------

Sub CreateAttractMode()
	With CreateGlfMode("attract", 120)
		.StartEvents = Array("reset_complete", "game_ended")
		.StopEvents = Array("ball_started")
		With .SlidePlayer()
			With .EventName("mode_attract_started")
				.Slide = "attract"
			End With
		End With
	End With
End Sub

'--------------------------------------------------------------------------
' Music: plays for the whole game. The sound stops when the mode does.
'--------------------------------------------------------------------------

Sub CreateMusicMode()
	With CreateGlfMode("music", 90)
		.StartEvents = Array("game_started")
		.StopEvents = Array("game_ended")
		With .SoundPlayer()
			With .EventName("mode_music_started")
				.Sound = "music"
			End With
		End With
	End With
End Sub

'--------------------------------------------------------------------------
' Base: the rules of a ball.
'   EventPlayer     turns a switch into an event with a name of our own
'   VariablePlayer  changes the score and "spins", which the slides read as
'                   state.score and state.spins
'   SlidePlayer     shows a slide; one with Expire lies over the others and
'                   goes away by itself
'   SoundPlayer     plays a sound
'   BallHolds       keeps a ball that enters the saucer until video mode is
'                   over. Without it the saucer kicks the ball straight out
'--------------------------------------------------------------------------

Sub CreateBaseMode()
	With CreateGlfMode("base", 100)
		.StartEvents = Array("ball_started")
		.StopEvents = Array("ball_will_end", "tilt")
		With .EventPlayer()
			.Add "s_spinner_active", Array("spinner_counted")
			.Add "spinner_counted{current_player.spins >= 25}", Array("spinner_jackpot")
			.Add "mode_base_started", Array("ball_intro")
		End With
		With .VariablePlayer()
			With .EventName("mode_base_started")
				With .Variable("bonus")
					.Action = "set"
					.Int = 0
				End With
			End With
			With .EventName("s_spinner_active")
				With .Variable("score")
					.Action = "add"
					.Int = 100
				End With
				With .Variable("spins")
					.Action = "add"
					.Int = 1
				End With
				With .Variable("bonus")
					.Action = "add"
					.Int = 25
				End With
			End With
			With .EventName("bumper_hit")
				With .Variable("score")
					.Action = "add"
					.Int = 50
				End With
				With .Variable("bonus")
					.Action = "add"
					.Int = 50
				End With
			End With
			With .EventName("ball_hold_video_held_ball")
				With .Variable("score")
					.Action = "add"
					.Int = 1000
				End With
				With .Variable("bonus")
					.Action = "add"
					.Int = 500
				End With
			End With
			With .EventName("spinner_jackpot")
				With .Variable("score")
					.Action = "add"
					.Int = 5000
				End With
				With .Variable("spins")
					.Action = "set"
					.Int = 0
				End With
			End With
			With .EventName("s_left_sling_active")
				With .Variable("score")
					.Action = "add"
					.Int = 10
				End With
				With .Variable("bonus")
					.Action = "add"
					.Int = 10
				End With
			End With
			With .EventName("s_right_sling_active")
				With .Variable("score")
					.Action = "add"
					.Int = 10
				End With
				With .Variable("bonus")
					.Action = "add"
					.Int = 10
				End With
			End With
		End With
		With .SlidePlayer()
			With .EventName("mode_base_started")
				.Slide = "game"
			End With
			With .EventName("ball_intro")
				.Slide = "ball"
				.Expire = 2.5
			End With
			With .EventName("spinner_jackpot")
				.Slide = "jackpot"
				.Expire = 3
			End With
		End With
		With .BallHolds("video")
			.BallsToHold = 1
			.HoldDevices = Array("saucer")
			.ReleaseAllEvents = Array("video_done", "timer_video_limit_complete")
		End With
		With .SoundPlayer()
			With .EventName("mode_base_started")
				.Sound = "start"
			End With
			With .EventName("s_spinner_active")
				.Sound = "spinner"
			End With
			With .EventName("spinner_jackpot")
				.Sound = "jackpot"
			End With
		End With
	End With
End Sub

'--------------------------------------------------------------------------
' Video mode: a game the media controller runs, in media-controller/video.js.
' It starts when the saucer holds a ball. The display then waits for a flipper
' or the lockdown bar button: the first press starts the game, the next ones
' jump. The mode stops when the game is over, and then the hold in the base
' mode lets the ball go.
'
'   to the media controller     video_jump    a flipper or the lockdown bar button was pressed
'   from the media controller   video_jumped  a hole was cleared: 500
'                               video_done    cleared them all, or crashed
'
' An event the EventPlayer posts goes to the media controller as well, and an
' event the media controller sends arrives here like any other.
'
' The timer frees the ball after 20 seconds without a press, so a player who
' walks away or a table with no media controller cannot keep it. Every press
' restarts it.
'--------------------------------------------------------------------------

Sub CreateVideoMode()
	With CreateGlfMode("video", 110)
		.StartEvents = Array("ball_hold_video_held_ball")
		.StopEvents = Array("video_done", "timer_video_limit_complete", "ball_will_end")
		With .Timers("video_limit")
			.StartRunning = True
			.Direction = "down"
			.StartValue = 20
			.EndValue = 0
			.TickInterval = 1000
			With .ControlEvents()
				.EventName = "video_jump"
				.Action = "restart"
			End With
		End With
		With .EventPlayer()
			.Add "s_left_flipper_active", Array("video_jump")
			.Add "s_right_flipper_active", Array("video_jump")
			.Add "s_lockbar_key_active", Array("video_jump")
		End With
		With .VariablePlayer()
			With .EventName("video_jumped")
				With .Variable("score")
					.Action = "add"
					.Int = 500
				End With
			End With
		End With
		With .SlidePlayer()
			With .EventName("mode_video_started")
				.Slide = "video"
			End With
		End With
		With .ShowPlayer()
			With .EventName("mode_video_started")
				.Key = "video_flash"
				.Show = "backglass_flash"
				.Loops = 1
				With .Tokens()
					.Add "lights", "l_backbox"
					.Add "color", "ffffff"
				End With
			End With
		End With
	End With
End Sub

'--------------------------------------------------------------------------
' Bonus: runs when a ball ends. UseWaitQueue holds the end of the ball until
' this mode stops, so the next ball is not served while the slide "bonus" is
' showing. The timer stops the mode after four seconds.
'--------------------------------------------------------------------------

Sub CreateBonusMode()
	With CreateGlfMode("bonus", 150)
		.StartEvents = Array("ball_ending{game.tilted == False}")
		.StopEvents = Array("timer_bonus_wait_complete")
		.UseWaitQueue = True
		With .Timers("bonus_wait")
			.StartRunning = True
			.Direction = "down"
			.StartValue = 4
			.EndValue = 0
			.TickInterval = 1000
		End With
		With .VariablePlayer()
			With .EventName("mode_bonus_started")
				With .Variable("score")
					.Action = "add"
					.Int = "current_player.bonus"
				End With
			End With
		End With
		With .SlidePlayer()
			With .EventName("mode_bonus_started")
				.Slide = "bonus"
			End With
		End With
		With .SoundPlayer()
			With .EventName("mode_bonus_started")
				.Sound = "bonus"
			End With
		End With
	End With
End Sub
