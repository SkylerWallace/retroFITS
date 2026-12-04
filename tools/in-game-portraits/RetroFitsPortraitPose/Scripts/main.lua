local UEHelpers = require("UEHelpers")
local preview
local previewPoseComponent
local snapshotPortraitHeight
local stagedPreview = false
local previewGeneration = 0
local prefix = "[retroFITS portrait] "

local function valid(object)
    return object ~= nil and object:IsValid()
end

local function loadAsset(path, className)
    local class = StaticFindObject("/Script/Engine." .. className)
    assert(valid(class), "Engine class is unavailable: " .. className)
    print(prefix .. "Resolving " .. className .. " " .. path .. "\n")
    local asset = StaticFindObject(path)
    if not valid(asset) then asset = LoadAsset(path) end
    assert(valid(asset), "Asset could not be loaded: " .. path)
    assert(asset:IsA(class), "Expected " .. className .. ": " .. path)
    print(prefix .. "Resolved " .. asset:GetFullName() .. "\n")
    return asset
end

local function clearPreview()
    previewGeneration = previewGeneration + 1
    if valid(preview) then
        preview:K2_DestroyActor()
    end
    preview = nil
    previewPoseComponent = nil
    snapshotPortraitHeight = nil
    stagedPreview = false
    print(prefix .. "Preview cleared\n")
end

local function spawnPreview(args)
    assert(#args >= 3 and #args <= 6 and (#args < 6 or args[6] == "stage"),
        "Usage: rfportrait_pose <mesh object path> <AnimSequence object path> <seconds> [settle seconds] [roll degrees] [stage]")
    local seconds = tonumber(args[3])
    assert(seconds and seconds >= 0 and seconds < math.huge, "Time must be finite and nonnegative")
    local settle = #args == 3 and 2 or tonumber(args[4])
    assert(settle and settle >= 0 and settle <= 60, "Settle time must be between 0 and 60 seconds")
    local roll = #args < 5 and 0 or tonumber(args[5])
    assert(roll and roll >= -360 and roll <= 360, "Roll must be between -360 and 360 degrees")
    local controller = UEHelpers.GetPlayerController()
    assert(valid(controller), "Load a playable save first")
    local pawn = controller.Pawn
    local anchor = pawn
    if not valid(anchor) and args[6] == "stage" then
        local manager = controller.PlayerCameraManager
        if valid(manager) then anchor = manager.ViewTarget.Target end
    end
    assert(valid(anchor), "No player pawn or cinematic camera available for preview placement")
    local world = anchor:GetWorld()
    assert(valid(world), "The player world is unavailable")

    local mesh = loadAsset(args[1], "SkeletalMesh")
    local animation = loadAsset(args[2], "AnimSequence")
    assert(seconds <= animation.SequenceLength, "Time exceeds animation length")
    local skeleton = mesh.Skeleton
    local animationSkeleton = animation.Skeleton
    assert(valid(skeleton) and valid(animationSkeleton)
        and skeleton:GetFullName() == animationSkeleton:GetFullName(),
        "Mesh and animation must use the same skeleton")

    local actorClass = StaticFindObject("/Script/Engine.SkeletalMeshActor")
    assert(valid(actorClass), "SkeletalMeshActor class is unavailable")
    local location = anchor:K2_GetActorLocation()
    local forward = anchor:GetActorForwardVector()
    local rotation = anchor:K2_GetActorRotation()
    local actor = world:SpawnActor(actorClass, {
        X = location.X + forward.X * 250,
        Y = location.Y + forward.Y * 250,
        Z = location.Z + (args[6] == "stage" and 12000 or 0) +
            (math.abs(roll) % 360 == 180 and 200 or 0),
    }, { Pitch = 0, Yaw = rotation.Yaw + 180, Roll = roll })
    assert(valid(actor), "Could not spawn a preview actor")

    local component
    local ok, failure = pcall(function()
        actor:SetActorEnableCollision(false)
        component = actor.SkeletalMeshComponent
        assert(valid(component), "Preview actor has no skeletal mesh component")
        print(prefix .. "Assigning mesh to preview\n")
        component:SetSkeletalMesh(mesh, true)
        if args[6] == "stage" then
            -- UE4 uses 1 for mesh LOD 0 and 0 for automatic selection.
            component:SetForcedLOD(1)
            -- AlwaysTickPoseAndRefreshBones, including outside the gameplay view.
            component.VisibilityBasedAnimTickOption = 0
            component.bEnableUpdateRateOptimizations = false
            print(prefix .. "Stage requested mesh LOD 0 and off-camera bone refresh\n")
        end
        component:PlayAnimation(animation, false)
        component:SetPlayRate(0)
        component:SetPosition(seconds, false)
        assert(math.abs(component:GetPosition() - seconds) < 0.01, "Animation did not seek to the requested time")
        component:SetComponentTickEnabled(true)
        if valid(component.ResumeClothingSimulation) then
            component:ResumeClothingSimulation()
        else
            print(prefix .. "Clothing resume function unavailable on this build\n")
        end
    end)
    if not ok then
        actor:K2_DestroyActor()
        error(failure, 0)
    end
    clearPreview()
    preview = actor
    stagedPreview = args[6] == "stage"
    print(prefix .. string.format("Preview posed at %.3f seconds\n", seconds))
    local generation = previewGeneration
    local function reportReady()
        if generation ~= previewGeneration or not valid(actor) or not valid(component) then return end
        local position = component:GetPosition()
        if math.abs(position - seconds) >= 0.01 then
            print(prefix .. string.format("Preview frame drifted to %.3f seconds\n", position))
            return
        end
        print(prefix .. string.format("Settle timer complete after %.2f seconds, frame held at %.3f\n",
            settle, position))
    end
    if settle == 0 then
        reportReady()
    else
        ExecuteWithDelay(math.floor(settle * 1000 + 0.5), function()
            ExecuteInGameThread(reportReady)
        end)
    end
end

local function listAssets(args)
    assert(#args == 1 and #args[1] >= 3, "Usage: rfportrait_assets <path fragment of at least 3 characters>")
    local fragment = args[1]:lower()
    local count = 0
    for _, className in ipairs({ "SkeletalMesh", "AnimSequence" }) do
        for _, asset in ipairs(FindAllOf(className) or {}) do
            if valid(asset) then
                local name = asset:GetFullName()
                if name:lower():find(fragment, 1, true) then
                    print(prefix .. name .. "\n")
                    count = count + 1
                end
            end
        end
    end
    print(prefix .. string.format("%d loaded assets matched\n", count))
end

local function capturePreview(args)
    assert(#args >= 1 and #args <= 4 and args[1]:match("^[%w_-]+$"), "Usage: rfportrait_capture <filename> [key|soft|ambient] [depth] [2048|4096]")
    local mode = args[2] or "rig"
    assert(mode == "key" or mode == "soft" or mode == "ambient" or mode == "rig", "Invalid lighting mode")
    local exportDepth = args[3] == "depth"
    assert(#args < 3 or exportDepth, "Expected depth as the third argument")
    local size = #args < 4 and 2048 or tonumber(args[4])
    assert(size == 2048 or size == 4096, "Expected a 2048 or 4096 pixel capture")
    assert(valid(preview), "Spawn the preview before capturing")
    local world = preview:GetWorld()
    local class = StaticFindObject("/Script/Engine.SceneCapture2D")
    local rendering = StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
    assert(valid(class) and valid(rendering), "Scene capture classes are unavailable")
    local origin = preview:K2_GetActorLocation()
    local forward = preview:GetActorForwardVector()
    local yaw = preview:K2_GetActorRotation().Yaw + 180
    local height = origin.Z + (snapshotPortraitHeight or 140)
    local mesh = preview.SkeletalMeshComponent
    if valid(previewPoseComponent) then
        mesh = previewPoseComponent
        local function bone(name)
            return mesh:GetSocketTransform(FName(name), 0).Translation
        end
        local left, right, nose = bone("L_Eye"), bone("R_Eye"), bone("C_Nose_a")
        local dx = nose.X - (left.X + right.X) / 2
        local dy = nose.Y - (left.Y + right.Y) / 2
        local length = math.sqrt(dx * dx + dy * dy)
        assert(length > 0.1, "Facial landmarks did not resolve")
        forward = {X = dx / length, Y = dy / length}
        yaw = math.deg(math.atan(-dy, -dx))
        height = nose.Z - 38
    end
    print(prefix .. "Offscreen capture world: " .. world:GetFullName() .. "\n")
    local camera = world:SpawnActor(class, {
        X = origin.X + forward.X * 350,
        Y = origin.Y + forward.Y * 350,
        Z = height,
    }, { Pitch = 0, Yaw = yaw, Roll = 0 })
    assert(valid(camera), "Could not spawn the portrait camera")
    local lights = {}
    local function cleanup()
        for _, light in ipairs(lights) do
            if valid(light) then light:K2_DestroyActor() end
        end
        if valid(camera) then camera:K2_DestroyActor() end
    end
    local ok, failure = pcall(function()
        local capture = camera.CaptureComponent2D
        assert(valid(capture), "Scene capture component is unavailable")
        capture.bCaptureEveryFrame = false
        capture.bCaptureOnMovement = false
        capture.FOVAngle = 23
        -- UE4: PRM_UseShowOnlyList and SCS_FinalColorLDR.
        capture.PrimitiveRenderMode = 2
        capture.CaptureSource = 2
        capture:ShowOnlyComponent(mesh)
        if stagedPreview then
            capture.MaxViewDistanceOverride = 650
            local exposureOk, exposureError = pcall(function()
                local settings = capture.PostProcessSettings
                settings.bOverride_AutoExposureMinBrightness = true
                settings.bOverride_AutoExposureMaxBrightness = true
                settings.AutoExposureMinBrightness = 1.0
                settings.AutoExposureMaxBrightness = 1.0
                capture.PostProcessBlendWeight = 1.0
                assert(settings.bOverride_AutoExposureMinBrightness and settings.bOverride_AutoExposureMaxBrightness
                    and settings.AutoExposureMinBrightness == 1.0 and settings.AutoExposureMaxBrightness == 1.0,
                    "Exposure overrides did not read back")
            end)
            print(prefix .. (exposureOk and "Capture exposure limits set to 1.0" or tostring(exposureError)) .. "\n")
            local aaOk, aaError = pcall(function()
                assert(valid(capture.SetShowFlagSettings), "Capture show-flag setter unavailable")
                capture:SetShowFlagSettings({
                    { ShowFlagName = "AntiAliasing", Enabled = true },
                    { ShowFlagName = "TemporalAA", Enabled = true },
                })
            end)
            print(prefix .. (aaOk and "Requested capture TemporalAA show flag" or tostring(aaError)) .. "\n")
            local lightClass = StaticFindObject("/Script/Engine.PointLight")
            assert(valid(lightClass), "Portrait light class is unavailable")
            local right = {X = -forward.Y, Y = forward.X}
            local function light(front, side, height, intensity)
                local actor = world:SpawnActor(lightClass, {
                    X = origin.X + forward.X * front + right.X * side,
                    Y = origin.Y + forward.Y * front + right.Y * side,
                    Z = origin.Z + height,
                }, { Pitch = 0, Yaw = 0, Roll = 0 })
                assert(valid(actor), "Could not spawn a portrait light")
                lights[#lights + 1] = actor
                local component = actor.PointLightComponent
                if not valid(component) then component = actor.LightComponent end
                assert(valid(component), "Portrait light component is unavailable")
                component:SetMobility(2)
                component:SetAttenuationRadius(600)
                component:SetIntensity(intensity)
                component:SetCastShadows(false)
            end
            if mode == "key" then
                light(150, -80, 180, 24000)
            elseif mode == "soft" then
                light(175, -52, 175, 16000)
                light(190, 105, 145, 2400)
            elseif mode == "rig" then
                light(150, -110, 225, 650)
                light(130, 125, 145, 220)
                light(-115, 70, 205, 360)
            end
        end
        print(prefix .. string.format("Capture mode=%s source=%s\n",
            tostring(capture.PrimitiveRenderMode), tostring(capture.CaptureSource)))
        -- RTF_RGBA8 produces a PNG through ExportRenderTarget.
        local target = rendering:CreateRenderTarget2D(world, size, size, 2,
            { R = 0, G = 0, B = 0, A = 1 }, false)
        assert(valid(target), "Could not create the portrait render target")
        capture.TextureTarget = target
        local warmupMs = 300
        local accumulate = stagedPreview
        if accumulate then
            capture.bAlwaysPersistRenderingState = true
            capture.bCaptureEveryFrame = true
            warmupMs = 2000
            if valid(preview.PrestreamTextures) then
                preview:PrestreamTextures(8.0, true, 0)
                print(prefix .. "Requested portrait texture prestreaming\n")
            end
            print(prefix .. "Warming up portrait capture history for 2 seconds\n")
        end
        local captureGeneration = previewGeneration
        ExecuteWithDelay(warmupMs, function()
            ExecuteInGameThread(function()
                if captureGeneration ~= previewGeneration or not valid(camera) or not valid(target) then
                    cleanup()
                    return
                end
                local captured, reason = pcall(function()
                    if accumulate then
                        capture.bCaptureEveryFrame = false
                    else
                        capture:CaptureScene()
                    end
                end)
                if not captured then cleanup(); print(prefix .. tostring(reason) .. "\n"); return end
                ExecuteWithDelay(500, function()
                    ExecuteInGameThread(function()
                        local exported, errorMessage = pcall(function()
                            assert(valid(world) and valid(camera) and valid(target), "Capture expired before export")
                            rendering:ExportRenderTarget(world, target, ".", args[1] .. ".png")
                            if exportDepth then
                                local depth = rendering:CreateRenderTarget2D(world, size, size, 6,
                                    { R = 0, G = 0, B = 0, A = 1 }, false)
                                assert(valid(depth), "Could not allocate offscreen depth target")
                                capture.CaptureSource = 4 -- SceneDepth in R.
                                capture.TextureTarget = depth
                                capture:CaptureScene()
                                rendering:ExportRenderTarget(world, depth, ".", args[1] .. ".hdr")
                            end
                        end)
                        cleanup()
                        print(prefix .. (exported and "Export requested: " .. args[1] .. ".png" or tostring(errorMessage)) .. "\n")
                    end)
                end)
            end)
        end)
    end)
    if not ok then
        cleanup()
        error(failure, 0)
    end
end

local mainCaptureActive = false
local function defaultLights()
    return {
        key = {150, -80, 180, 24000, 1, 1, 1},
        fill = {175, 110, 150, 8000, 1, 1, 1},
        rim = {-115, 75, 205, 11000, 1, 1, 1},
    }
end
local portraitLights = defaultLights()
local nightGrade = "off"
local nightLookup
local function captureMainView(args)
    local mode = args[4] or "key"
    assert(#args <= 6 and (mode == "rig" or mode == "ambient" or mode == "probe" or mode == "key" or mode == "soft")
        and (#args < 6 or args[6] == "transparent" or args[6] == "plate" or args[6] == "depth"),
        "Usage: rfportrait_main_capture [FOV] [warmup] [scale] [key|soft|rig|ambient|probe] [EV100] [transparent|plate|depth]")
    local transparent = args[6] == "transparent"
    local plate = args[6] == "plate"
    local depth = args[6] == "depth"
    local fov = #args == 0 and 25 or tonumber(args[1])
    local warmup = #args < 2 and 2 or tonumber(args[2])
    local scale = #args < 3 and 2 or tonumber(args[3])
    assert(scale == 1 or scale == 2 or scale == 4, "Capture scale must be 1, 2, or 4")
    assert(fov and fov >= 10 and fov <= 75, "FOV must be between 10 and 75 degrees")
    assert(warmup and warmup >= 0.25 and warmup <= 10, "Warmup must be between 0.25 and 10 seconds")
    local ev = #args >= 5 and tonumber(args[5]) or nil
    assert(#args < 5 or (ev and ev >= -10 and ev <= 20), "EV100 must be between -10 and 20")
    if stagedPreview and ev == nil then ev = 1 end
    assert(valid(preview), "Spawn a preview first")
    assert(not transparent or (scale == 2 and stagedPreview), "Transparent capture requires a staged preview at 2x")
    assert(not depth or (scale == 2 and stagedPreview), "Depth test requires a staged preview at 2x")
    assert(not mainCaptureActive, "A main-camera capture is already active")
    local controller = UEHelpers.GetPlayerController()
    assert(valid(controller), "Player controller unavailable")
    local manager = controller.PlayerCameraManager
    local original = valid(manager) and manager.ViewTarget.Target
    assert(valid(original), "Could not identify the original view target")
    local world = preview:GetWorld()
    local class = StaticFindObject("/Script/Engine.CameraActor")
    local system = StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
    assert(valid(class) and valid(system), "Main-camera capture classes unavailable")
    local origin = preview:K2_GetActorLocation()
    local forward = preview:GetActorForwardVector()
    local yaw = preview:K2_GetActorRotation().Yaw + 180
    local aim = {X = origin.X, Y = origin.Y, Z = origin.Z + 140}
    local distance = 350
    if valid(previewPoseComponent) then
        local function bone(name)
            return previewPoseComponent:GetSocketTransform(FName(name), 0).Translation
        end
        local left, right, nose = bone("L_Eye"), bone("R_Eye"), bone("C_Nose_a")
        local x, y = (left.X + right.X) / 2, (left.Y + right.Y) / 2
        local dx, dy = nose.X - x, nose.Y - y
        local length = math.sqrt(dx * dx + dy * dy)
        assert(length > 0.1, "Facial landmarks did not resolve")
        forward = {X = dx / length, Y = dy / length}
        yaw = math.deg(math.atan(-dy, -dx))
        aim = {X = x, Y = y, Z = (left.Z + right.Z) / 2 - 22}
        distance = 380
        if scale == 4 then
            aim = {X = origin.X, Y = origin.Y, Z = nose.Z - 38}
            distance = 350
        end
        if scale ~= 4 then origin = {X = x, Y = y, Z = aim.Z - 140} end
        print(prefix .. string.format("Framed from evaluated eye and nose landmarks (yaw %.1f)\n", yaw))
    end
    local camera = world:SpawnActor(class, {
        X = aim.X + forward.X * distance,
        Y = aim.Y + forward.Y * distance,
        Z = aim.Z,
    }, { Pitch = 0, Yaw = yaw, Roll = 0 })
    assert(valid(camera), "Could not spawn the main-view camera")
    local lights = {}
    local maskComponent
    local originalMask
    local hiddenPreview
    local depthActor, depthTarget, depthRendering
    local function restore()
        if valid(depthActor) then depthActor:K2_DestroyActor() end
        if valid(hiddenPreview) then hiddenPreview:SetActorHiddenInGame(false) end
        if valid(maskComponent) then
            local restored, reason = pcall(function() maskComponent:SetRenderCustomDepth(originalMask) end)
            if not restored then print(prefix .. tostring(reason) .. "\n") end
        end
        if valid(controller) and valid(original) and valid(manager) and valid(camera) then
            local current = manager.ViewTarget.Target
            if valid(current) and current:GetFullName() == camera:GetFullName() then
                controller:SetViewTargetWithBlend(original, 0, 0, 0, false)
            end
        end
        for _, light in ipairs(lights) do
            if valid(light) then light:K2_DestroyActor() end
        end
        if valid(camera) then camera:K2_DestroyActor() end
        mainCaptureActive = false
        print(prefix .. "Main-camera test finished\n")
    end
    local ok, failure = pcall(function()
        assert(valid(camera.CameraComponent), "Camera component unavailable")
        camera.CameraComponent.FieldOfView = fov
        if scale == 4 then
            camera.CameraComponent.AspectRatio = 1
            camera.CameraComponent.bConstrainAspectRatio = true
        end
        if ev ~= nil then
            local settings = camera.CameraComponent.PostProcessSettings
            settings.AutoExposureMinBrightness = ev
            settings.AutoExposureMaxBrightness = ev
            settings.bOverride_AutoExposureMinBrightness = true
            settings.bOverride_AutoExposureMaxBrightness = true
            camera.CameraComponent.PostProcessBlendWeight = 1
            assert(settings.bOverride_AutoExposureMinBrightness and settings.bOverride_AutoExposureMaxBrightness
                and math.abs(settings.AutoExposureMinBrightness - ev) < 0.01
                and math.abs(settings.AutoExposureMaxBrightness - ev) < 0.01, "Exposure settings did not read back")
            print(prefix .. string.format("Main-view exposure limits set to %.2f\n", ev))
        end
        if nightGrade ~= "off" then
            local settings = camera.CameraComponent.PostProcessSettings
            if nightGrade == "lut" or nightGrade == "full" then
                assert(valid(nightLookup), "Gold Saucer night lookup table is not loaded")
                settings.ColorCorrectionLookUpTable = nightLookup
                settings.bOverride_ColorCorrectionLookUpTable = true
                assert(settings.bOverride_ColorCorrectionLookUpTable
                    and valid(settings.ColorCorrectionLookUpTable)
                    and settings.ColorCorrectionLookUpTable:GetFullName() == nightLookup:GetFullName(),
                    "Night color lookup table did not read back")
                print(prefix .. "Night color lookup applied: " .. nightLookup:GetFullName() .. "\n")
            end
            if nightGrade == "exposure" or nightGrade == "full" then
                settings.bOverride_AutoExposureMethod = true
                settings.AutoExposureMethod = 2
                assert(settings.bOverride_AutoExposureMethod and settings.AutoExposureMethod == 2,
                    "Manual exposure mode did not read back")
            end
            if nightGrade == "white" or nightGrade == "full" then
                settings.bOverride_WhiteTemp = true
                settings.WhiteTemp = 6500
                settings.bOverride_WhiteTint = true
                settings.WhiteTint = 0
            end
            if nightGrade == "full" then
                settings.bOverride_VignetteIntensity = true
                settings.VignetteIntensity = 0.333333
                settings.bOverride_ExposureBias = true
                settings.ExposureBias = -4
                assert(settings.bOverride_ExposureBias and settings.ExposureBias == -4,
                    "Night exposure bias did not read back")
                print(prefix .. "Night exposure bias applied: -4\n")
            end
            camera.CameraComponent.PostProcessBlendWeight = 1
            print(prefix .. "Night grade camera mode: " .. nightGrade .. "\n")
        end
        if mode ~= "ambient" then
            local lightClass = StaticFindObject("/Script/Engine.PointLight")
            assert(valid(lightClass), "Portrait light class is unavailable")
            local right = {X = -forward.Y, Y = forward.X}
            local probe = mode == "probe"
            local rig = {probe and {150, -80, 180, 30000, 1, 0, 0} or portraitLights.key}
            if mode == "soft" then
                rig[1] = {175, -52, 175, 16000, 1, 1, 1}
                rig[2] = {190, 105, 145, 2400, 1, 1, 1}
            elseif mode == "rig" then
                rig[2] = portraitLights.fill
                rig[3] = portraitLights.rim
            end
            for _, setting in ipairs(rig) do
                local front, side, height, intensity, r, g, b = table.unpack(setting)
                local light = world:SpawnActor(lightClass, {
                    X = origin.X + forward.X * front + right.X * side,
                    Y = origin.Y + forward.Y * front + right.Y * side,
                    Z = origin.Z + height,
                }, { Pitch = 0, Yaw = 0, Roll = 0 })
                assert(valid(light), "Could not spawn a portrait light")
                lights[#lights + 1] = light
                local component = light.PointLightComponent
                if not valid(component) then component = light.LightComponent end
                assert(valid(component), "Portrait light component unavailable")
                component:SetMobility(2) -- Movable
                if mode == "soft" then component:SetAttenuationRadius(600) end
                component:SetIntensity(intensity)
                component:SetCastShadows(false)
                component:SetLightColor({ R = r, G = g, B = b, A = 1 }, false)
                if probe then
                    print(prefix .. string.format("Red light probe: mobility=%s intensity=%s radius=%s\n",
                        tostring(component.Mobility), tostring(component.Intensity),
                        tostring(component.AttenuationRadius)))
                end
            end
            print(prefix .. "Main-view lighting ready: " .. mode .. "\n")
        end
        if valid(preview.PrestreamTextures) then preview:PrestreamTextures(warmup + 6, true, 0) end
        assert(valid(system.ExecuteConsoleCommand), "Screenshot command is unavailable")
        if depth then
            local captureClass = StaticFindObject("/Script/Engine.SceneCapture2D")
            depthRendering = StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
            assert(valid(captureClass) and valid(depthRendering), "Depth capture classes unavailable")
            depthActor = world:SpawnActor(captureClass, camera:K2_GetActorLocation(), camera:K2_GetActorRotation())
            assert(valid(depthActor), "Could not spawn the depth camera")
            local capture = depthActor.CaptureComponent2D
            assert(valid(capture), "Depth camera component unavailable")
            capture.bCaptureEveryFrame = false
            capture.bCaptureOnMovement = false
            capture.FOVAngle = fov
            if not valid(previewPoseComponent) then
                capture.PrimitiveRenderMode = 2
                capture:ShowOnlyComponent(preview.SkeletalMeshComponent)
            end
            capture.CaptureSource = 4 -- SceneDepth in R, in world units.
            -- Match the measured 2560x1440 viewport's 2x screenshot.
            -- Unreal's HDR exporter expects a half-float RGBA target.
            depthTarget = depthRendering:CreateRenderTarget2D(world, 5120, 2880, 6,
                { R = 0, G = 0, B = 0, A = 1 }, false)
            assert(valid(depthTarget), "Could not allocate a floating-point depth target")
            capture.TextureTarget = depthTarget
        end
        if transparent then
            system:ExecuteConsoleCommand(world, "r.CustomDepth", controller)
            local component = preview.SkeletalMeshComponent
            assert(valid(component) and valid(component.SetRenderCustomDepth)
                and type(component.bRenderCustomDepth) == "boolean", "Preview custom-depth control unavailable")
            originalMask = component.bRenderCustomDepth
            maskComponent = component
            component:SetRenderCustomDepth(true)
            assert(component.bRenderCustomDepth == true, "Preview custom-depth flag did not read back")
            print(prefix .. "Preview custom-depth flag enabled; queried renderer r.CustomDepth\n")
        elseif plate then
            hiddenPreview = preview
            hiddenPreview:SetActorHiddenInGame(true)
        end
        mainCaptureActive = true
        controller:SetViewTargetWithBlend(camera, 0, 0, 0, false)
        ExecuteWithDelay(math.floor(warmup * 1000 + 0.5), function()
            ExecuteInGameThread(function()
                local shotOk, reason = pcall(function()
                    local current = manager.ViewTarget.Target
                    assert(valid(camera) and valid(current) and current:GetFullName() == camera:GetFullName(),
                        "Game did not retain the test camera")
                    local command = transparent and "HighResShot 2 0 0 0 0 1"
                        or (scale == 4 and "HighResShot 4096x4096" or scale == 2 and "HighResShot 2" or "Shot")
                    system:ExecuteConsoleCommand(world, command, controller)
                    if depth then
                        depthActor.CaptureComponent2D:CaptureScene()
                        print(prefix .. "5120x2880 scene-depth pass requested\n")
                    end
                    print(prefix .. string.format("Main-camera screenshot requested at %.1f° FOV after %.2f seconds (%dx)\n",
                        fov, warmup, scale))
                end)
                if not shotOk then print(prefix .. tostring(reason) .. "\n") end
                ExecuteWithDelay(scale > 1 and 3500 or 600, function()
                    ExecuteInGameThread(function()
                        if shotOk and depth and valid(depthActor) and valid(depthTarget) then
                            local ok, message = pcall(function()
                                depthRendering:ExportRenderTarget(world, depthTarget, ".", "beachbabes-depth.hdr")
                            end)
                            print(prefix .. (ok and "Depth HDR export requested" or tostring(message)) .. "\n")
                        end
                        restore()
                    end)
                end)
            end)
        end)
    end)
    if not ok then restore(); error(failure, 0) end
end

local handlers = {}
local function register(name, handler)
    handlers[name] = function(args)
        local ok, failure = pcall(handler, args)
        if not ok then
            print(prefix .. tostring(failure) .. "\n")
        end
    end
    RegisterConsoleCommandHandler(name, function(_, args)
        handlers[name](args)
        return true
    end)
end

register("rfportrait_pose", spawnPreview)
local posePresets = {
    ["tifa-idle"] = {"/Game/Motion/Player/PC0002_Tifa/Event00/NT_Idle01_1.NT_Idle01_1", "0.25"},
    ["tifa-attack"] = {"/Game/Motion/Player/PC0002_Tifa/Battle00/B_NAttack01_0.B_NAttack01_0", "0.40"},
}
register("rfportrait_preset", function(args)
    if #args == 0 then
        print(prefix .. "Pose presets: tifa-idle, tifa-attack\n")
        return
    end
    local preset = posePresets[args[1]]
    assert(#args == 2 and preset, "Usage: rfportrait_preset <tifa-idle|tifa-attack> <mesh object path>")
    spawnPreview({args[2], preset[1], preset[2], "2", "0", "stage"})
end)
register("rfportrait_assets", listAssets)
register("rfportrait_clear", clearPreview)
register("rfportrait_capture", capturePreview)
register("rfportrait_main_capture", captureMainView)
register("rfportrait_night_grade", function(args)
    local mode = args[1]
    assert(#args == 1 and (mode == "off" or mode == "exposure" or mode == "white" or mode == "lut" or mode == "full"),
        "Usage: rfportrait_night_grade off|exposure|white|lut|full")
    if mode == "lut" or mode == "full" then
        local package = "/Game/Lighting/LUT/1000-EASTC/1000-EASTC_night_HDR"
        local path = package .. ".1000-EASTC_night_HDR"
        nightLookup = StaticFindObject(path)
        if not valid(nightLookup) then
            local system = StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
            if valid(system.MakeSoftObjectPath) and valid(system.Conv_SoftObjectPathToSoftObjectReference)
                and valid(system.LoadAsset_Blocking) then
                local ok, asset = pcall(function()
                    local softPath = system:MakeSoftObjectPath(path)
                    local reference = system:Conv_SoftObjectPathToSoftObjectReference(softPath)
                    return system:LoadAsset_Blocking(reference)
                end)
                print(prefix .. "Night LUT soft-reference load: " ..
                    (ok and tostring(valid(asset)) or tostring(asset)) .. "\n")
                if ok and valid(asset) then nightLookup = asset end
            end
        end
        if not valid(nightLookup) then
            LoadAsset(package)
            nightLookup = StaticFindObject(path)
        end
        if not valid(nightLookup) then
            nightLookup = loadAsset("/RetroFITSNightGrade/GoldSaucerNight.GoldSaucerNight", "VolumeTexture")
        end
        assert(nightLookup:IsA(StaticFindObject("/Script/Engine.VolumeTexture")), "Expected a volume texture")
    end
    nightGrade = mode
    print(prefix .. "Night grade selected: " .. mode .. "\n")
end)
register("rfportrait_light", function(args)
    if #args == 1 and args[1] == "reset" then
        portraitLights = defaultLights()
        print(prefix .. "Lighting presets reset\n")
        return
    end
    local name = args[1]
    assert(#args == 8 and portraitLights[name],
        "Usage: rfportrait_light <key|fill|rim> <front> <side> <height> <intensity> <r> <g> <b> | reset")
    local values = {}
    for i = 1, 7 do
        local value = tonumber(args[i + 1])
        local lo, hi = -2000, 2000
        if i == 4 then lo, hi = 0, 100000 end
        if i > 4 then lo, hi = 0, 1 end
        assert(value and value >= lo and value <= hi, "Invalid light setting at argument " .. (i + 1))
        values[i] = value
    end
    portraitLights[name] = values
    print(prefix .. "Updated " .. name .. " for the next capture\n")
end)
-- Local test control for builds where the Unreal console does not open.
local commandPath = debug.getinfo(1, "S").source:match("^@(.+)[/\\][^/\\]+$")
if commandPath then
    local snapshotPath = commandPath .. "/tifa-cutscene-bones.tsv"
    local function applySnapshot(args)
        assert(#args <= 1, "Usage: rfportrait_apply_snapshot [Tifa mesh path]")
        local meshPath = args[1] or "/BeachBabes/MetaData/tifa_beachbabe.tifa_beachbabe"
        local rows = {}
        local file = assert(io.open(snapshotPath, "r"))
        file:read("*l")
        for line in file:lines() do
            local fields = {}
            for field in line:gmatch("[^\t]+") do fields[#fields + 1] = field end
            rows[#rows + 1] = fields
        end
        file:close()
        assert(#rows > 0, "Snapshot contains no bones")
        local poseClass = StaticFindObject("/Script/Engine.PoseableMeshComponent")
        assert(valid(poseClass), "PoseableMeshComponent class unavailable")
        spawnPreview({meshPath,
            "/Game/Motion/Player/PC0002_Tifa/Event00/NT_Idle01_1.NT_Idle01_1", "0.25", "0", "0", "stage"})
        local ok, failure = pcall(function()
            assert(valid(preview.AddComponentByClass), "Actor.AddComponentByClass is unavailable")
            local component = preview:AddComponentByClass(poseClass, false, {
                Translation = {X = 0, Y = 0, Z = 0},
                Rotation = {X = 0, Y = 0, Z = 0, W = 1},
                Scale3D = {X = 1, Y = 1, Z = 1},
            }, false)
            assert(valid(component), "Could not create the poseable mesh component")
            local original = preview.SkeletalMeshComponent
            component:SetSkeletalMesh(original.SkeletalMesh, true)
            component:SetForcedLOD(1)
            local applied = 0
            for _, row in ipairs(rows) do
                local name = FName(row[1])
                if component:GetBoneIndex(name) >= 0 then
                    component:SetBoneTransformByName(name, {
                        Translation = {X = tonumber(row[2]), Y = tonumber(row[3]), Z = tonumber(row[4])},
                        Rotation = {X = tonumber(row[5]), Y = tonumber(row[6]), Z = tonumber(row[7]), W = tonumber(row[8])},
                        Scale3D = {X = tonumber(row[9]), Y = tonumber(row[10]), Z = tonumber(row[11])},
                    }, 1) -- EBoneSpaces::ComponentSpace
                    applied = applied + 1
                    if row[1] == "C_Head_a" then snapshotPortraitHeight = tonumber(row[4]) - 12 end
                end
            end
            assert(applied > 0, "No snapshot bones matched the outfit")
            original:SetVisibility(false, false)
            previewPoseComponent = component
            print(prefix .. string.format("Applied %d of %d snapshot bones\n", applied, #rows))
        end)
        if not ok then clearPreview(); error(failure, 0) end
    end
    register("rfportrait_apply_snapshot", applySnapshot)
    register("rfportrait_cutscene_preset", function(args)
        assert(args[1] == "tifa-costa-hand-on-hip", "Usage: rfportrait_cutscene_preset tifa-costa-hand-on-hip [Tifa mesh path]")
        table.remove(args, 1)
        applySnapshot(args)
    end)
    register("rfportrait_sample_tifa", function(args)
        assert(#args == 0, "Usage: rfportrait_sample_tifa")
        local matches = {}
        for _, component in ipairs(FindAllOf("SkeletalMeshComponent") or {}) do
            if valid(component) and valid(component.SkeletalMesh)
                and component.SkeletalMesh:GetFullName():find("PC0002_09_Tifa_CostaClothing2", 1, true) then
                matches[#matches + 1] = component
            end
        end
        assert(#matches == 1, "Expected exactly one live Shining Spirit mesh component")
        local component = matches[1]
        assert(valid(component.GetNumBones) and valid(component.GetBoneName) and valid(component.GetSocketTransform),
            "Bone sampling functions unavailable")
        local count = component:GetNumBones()
        assert(type(count) == "number" and count > 0 and count <= 2048, "Invalid bone count")
        local rows = {"bone\tx\ty\tz\tqx\tqy\tqz\tqw\tsx\tsy\tsz"}
        for i = 0, count - 1 do
            local name = component:GetBoneName(i)
            local transform = component:GetSocketTransform(name, 2) -- RTS_Component
            local p, q, s = transform.Translation, transform.Rotation, transform.Scale3D
            rows[#rows + 1] = string.format("%s\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g",
                name:ToString(), p.X, p.Y, p.Z, q.X, q.Y, q.Z, q.W, s.X, s.Y, s.Z)
        end
        local file = assert(io.open(snapshotPath, "w"))
        file:write(table.concat(rows, "\n"), "\n")
        file:close()
        print(prefix .. string.format("Sampled %d bones from %s\n", count, component:GetFullName()))
    end)
    commandPath = commandPath .. "/portrait-command.txt"
    LoopAsync(500, function()
        local file = io.open(commandPath, "r")
        if not file then return false end
        local command = file:read("*l")
        file:close()
        if not os.remove(commandPath) or not command then return false end
        local args = {}
        for token in command:gmatch("%S+") do args[#args + 1] = token end
        local handler = handlers[table.remove(args, 1)]
        if handler then
            ExecuteInGameThread(function() handler(args) end)
        end
        return false
    end)
    print(prefix .. "Local command file: " .. commandPath .. "\n")
end

