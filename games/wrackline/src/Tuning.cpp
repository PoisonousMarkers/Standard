#include "Tuning.h"
#include <nlohmann/json.hpp>

namespace wl {

namespace {

template <typename T, typename Fn> const ComponentInfo& describe(const char* name, Fn fn) {
    static const ComponentInfo info = [&] {
        ComponentInfo i;
        i.name = name;
        ComponentBuilder<T> b(i);
        fn(b);
        return i;
    }();
    return info;
}

FieldOptions range(float min, float max, float speed, const char* tip = "") {
    return {.min = min, .max = max, .speed = speed, .tooltip = tip};
}

const ComponentInfo& movementInfo() {
    using M = MovementTuning;
    return describe<M>("Movement", [](ComponentBuilder<M>& b) {
        b.field("Jog Speed", &M::jogSpeed, range(1, 10, 0.05f, "m/s"))
            .field("Backwards Speed", &M::backSpeed, range(1, 10, 0.05f, "m/s"))
            .field("Sprint Speed", &M::sprintSpeed, range(2, 14, 0.05f, "m/s"))
            .field("Aimed Walk Speed", &M::aimSpeed, range(0.5f, 8, 0.05f, "m/s"))
            .field("Crouch Speed", &M::crouchSpeed, range(0.5f, 8, 0.05f, "m/s"))
            .field("Sprint Cone", &M::sprintCone, range(10, 90, 1, "Degrees either side of the look direction"))
            .field("Acceleration", &M::acceleration, range(2, 40, 0.1f, "How sharply you reach a speed on the ground"))
            .field("Sprint Build Up", &M::sprintBuild, range(1, 40, 0.1f, "The same, from a jog up to a sprint"))
            .field("Turning", &M::turning, range(2, 40, 0.1f, "How fast your way swings round, keeping its speed"))
            .field("Air Control", &M::airControl, range(0, 1, 0.01f, "Share of that in the air"))
            .field("Standing Height", &M::standHeight, range(1.4f, 2.2f, 0.01f, "m"))
            .field("Crouched Height", &M::crouchHeight, range(0.8f, 1.6f, 0.01f, "m"))
            .field("Crouch Time", &M::crouchTime, range(0.02f, 0.6f, 0.01f, "s"))
            .field("Jump Speed", &M::jumpSpeed, range(1, 10, 0.05f, "m/s upward; 6.25 rises 1.27 m"))
            .field("Late Jump", &M::coyoteTime, range(0, 0.4f, 0.01f, "Seconds a jump still works after leaving a ledge"))
            .field("Early Press", &M::bufferTime, range(0, 0.4f, 0.01f, "Seconds a press is remembered before landing"))
            .field("Slide Speed", &M::slideSpeed, range(3, 14, 0.05f, "m/s at the start"))
            .field("Slide End Speed", &M::slideEndSpeed, range(1, 8, 0.05f, "m/s when it ends"))
            .field("Slide Time", &M::slideTime, range(0.2f, 3, 0.01f, "s on flat ground"))
            .field("Slide Keep Slope", &M::slideKeepSlope, range(0, 30, 0.5f, "Degrees downhill that keep it going"))
            .field("Slide Steering", &M::slideSteer, range(0, 240, 1, "Degrees a second"))
            .field("Lowest Climb", &M::mantleMin, range(0.3f, 1, 0.01f, "m"))
            .field("Low Climb Up To", &M::mantleLowMax, range(0.6f, 1.8f, 0.01f, "m"))
            .field("High Climb Up To", &M::mantleMax, range(1.2f, 3, 0.01f, "m"))
            .field("Low Climb Time", &M::mantleLowTime, range(0.1f, 2, 0.01f, "s"))
            .field("High Climb Time", &M::mantleHighTime, range(0.1f, 2, 0.01f, "s"))
            .field("Climb Keeps Speed", &M::mantleKeepSpeed, range(0, 1, 0.01f, "Share kept after a low climb"))
            .field("Roll Distance", &M::rollDistance, range(0.5f, 8, 0.05f, "m"))
            .field("Roll Time", &M::rollTime, range(0.1f, 1, 0.01f, "s"))
            .field("Stamina", &M::staminaMax, range(10, 400, 1))
            .field("Stamina Refill", &M::staminaRefill, range(0, 100, 0.5f, "Per second"))
            .field("Stamina Delay", &M::staminaDelay, range(0, 4, 0.05f, "Seconds without using any before it refills"))
            .field("Stamina To Sprint Again", &M::staminaUnblock, range(0, 100, 1, "After it has hit zero"))
            .field("Sprint Cost", &M::sprintCost, range(0, 50, 0.5f, "Per second"))
            .field("Slide Cost", &M::slideCost, range(0, 100, 0.5f))
            .field("Jump Cost", &M::jumpCost, range(0, 100, 0.5f))
            .field("High Climb Cost", &M::mantleHighCost, range(0, 100, 0.5f))
            .field("Roll Cost", &M::rollCost, range(0, 100, 0.5f))
            .field("Safe Fall", &M::fallSafe, range(0, 20, 0.1f, "m"))
            .field("Fall Damage", &M::fallDamage, range(0, 50, 0.5f, "Health for each metre past it"))
            .field("Carried Weight", &M::carried, range(0, 60, 0.5f, "kg: slower past 15, no slide past 30, walking only past 45"))
            .field("Wading Speed", &M::wadeSpeed, range(0.1f, 1, 0.01f, "Share, 0.3 to 0.7 m deep"))
            .field("Deep Wading Speed", &M::deepWadeSpeed, range(0.1f, 1, 0.01f, "Share, 0.7 to 1.2 m deep"))
            .field("Swim Speed", &M::swimSpeed, range(0.2f, 6, 0.05f, "m/s"))
            .field("Silt Speed", &M::siltSpeed, range(0.1f, 1, 0.01f, "Share"))
            .field("Heard: Jog", &M::noiseJog, range(0, 200, 1, "m"))
            .field("Heard: Sprint", &M::noiseSprint, range(0, 200, 1, "m"))
            .field("Heard: Aimed Walk", &M::noiseAim, range(0, 200, 1, "m"))
            .field("Heard: Crouch", &M::noiseCrouch, range(0, 200, 1, "m"))
            .field("Heard: Slide", &M::noiseSlide, range(0, 200, 1, "m"))
            .field("Heard: Jump", &M::noiseJump, range(0, 200, 1, "m"))
            .field("Heard: Low Climb", &M::noiseMantleLow, range(0, 200, 1, "m"))
            .field("Heard: High Climb", &M::noiseMantleHigh, range(0, 200, 1, "m"))
            .field("Heard: Roll", &M::noiseRoll, range(0, 200, 1, "m"))
            .field("Heard: Shallow Water Adds", &M::noiseSplash, range(0, 200, 1, "m"))
            .field("Heard: Wading", &M::noiseWade, range(0, 200, 1, "m"))
            .field("Heard: Swimming", &M::noiseSwim, range(0, 200, 1, "m"))
            .field("Heard: Silt", &M::noiseSilt, range(0, 200, 1, "m"))
            .field("Heard: In Quiet Boots", &M::quietBoots, range(0, 1, 0.01f, "Share of the distance: steps, landings and slides"));
    });
}

const ComponentInfo& cameraInfo() {
    using C = CameraTuning;
    return describe<C>("Camera", [](ComponentBuilder<C>& b) {
        b.field("Distance", &C::distance, range(0.8f, 6, 0.02f, "m behind you"))
            .field("Aiming Distance", &C::aimDistance, range(0.5f, 4, 0.02f, "m"))
            .field("Shoulder Offset", &C::shoulder, range(0, 1.2f, 0.01f, "m"))
            .field("Aiming Shoulder Offset", &C::aimShoulder, range(0, 1.2f, 0.01f, "m"))
            .field("Shoulder Swap Time", &C::shoulderTime, range(0.02f, 1, 0.01f, "s"))
            .field("Height", &C::pivotHeight, range(0.8f, 2.2f, 0.01f, "m"))
            .field("Crouched Height", &C::crouchPivot, range(0.4f, 1.6f, 0.01f, "m"))
            .field("Field Of View", &C::fov, range(50, 70, 0.5f, "Degrees, top to bottom"))
            .field("Aiming Field Of View", &C::aimFov, range(15, 70, 0.5f, "Degrees"))
            .field("Sprint Adds", &C::sprintFov, range(0, 20, 0.5f, "Degrees"))
            .field("Look Down Limit", &C::pitchMin, range(-85, 0, 1, "Degrees"))
            .field("Look Up Limit", &C::pitchMax, range(0, 85, 1, "Degrees"))
            .field("Wall Clearance", &C::sweepRadius, range(0.16f, 0.28f, 0.01f, "m"))
            .field("Ease Back Time", &C::returnTime, range(0.02f, 1, 0.01f, "Seconds to move out again after a wall"))
            .field("Hide Body Closer Than", &C::fadeDistance, range(0, 2, 0.02f, "m"))
            .field("Stair Smoothing", &C::stepSmoothing, range(3, 60, 0.5f, "Higher follows steps more tightly"))
            .field("Follow", &C::follow, range(4, 80, 0.5f, "How closely the view keeps up when you start, stop and turn"))
            .field("Landing Dip", &C::landDip, range(0, 0.4f, 0.005f, "m"));
    });
}

const ComponentInfo& motionInfo() {
    using M = MotionTuning;
    return describe<M>("Motion", [](ComponentBuilder<M>& b) {
        b.field("Fluid", &M::fluid)
            .field("Feet Stay Up To", &M::footTurn, range(10, 80, 1, "Degrees you can look round before the feet step after you"))
            .field("Step Time", &M::stepTime, range(0.12f, 0.6f, 0.01f, "s"))
            .field("Bounce", &M::bounce, range(0, 2, 0.05f, "Times"))
            .field("Lean", &M::lean, range(0, 2, 0.05f, "Times"))
            .field("View Drops Back", &M::cameraBack, range(0, 1, 0.01f, "m, in a sprint"))
            .field("View Tips In Turns", &M::cameraRoll, range(0, 4, 0.1f, "Degrees"));
    });
}

const ComponentInfo& controlsInfo() {
    using C = ControlSettings;
    return describe<C>("Controls", [](ComponentBuilder<C>& b) {
        b.field("Mouse Sensitivity", &C::sensitivity, range(0.1f, 5, 0.01f))
            .field("Aiming Sensitivity", &C::aimSensitivity, range(0.1f, 5, 0.01f))
            .field("Stick Speed", &C::stickSpeed, range(30, 500, 1, "Degrees a second"))
            .field("Invert Up And Down", &C::invertY)
            .field("Sprint Is A Toggle", &C::sprintToggle)
            .field("Crouch Is Held", &C::crouchHold)
            .field("Aim Is A Toggle", &C::aimToggle)
            .field("Screen Shake", &C::shake)
            .field("Hints", &C::hints)
            .field("Volume", &C::volume, range(0, 1, 0.01f));
    });
}

const ComponentInfo& shootingInfo() {
    using S = ShootingTuning;
    return describe<S>("Shooting", [](ComponentBuilder<S>& b) {
        b.field("Weak Point Damage", &S::weakPoint, range(1, 10, 0.05f, "Times the damage"))
            .field("Part Damage To Core", &S::partToCore, range(0, 1, 0.01f, "Share"))
            .field("Recoil Returns", &S::recoilReturn, range(0, 1, 0.01f, "Share that comes back by itself"))
            .field("Recoil Return Time", &S::recoilReturnTime, range(0.05f, 1, 0.01f, "s"))
            .field("Moving Spread, Hip", &S::moveSpreadHip, range(0, 6, 0.05f, "Degrees added at a jog"))
            .field("Moving Spread, Aiming", &S::moveSpreadAim, range(0, 6, 0.05f, "Degrees added at a jog"))
            .field("Air Spread", &S::airSpread, range(0, 10, 0.05f, "Degrees added off the ground"))
            .field("Crouch Spread", &S::crouchSpread, range(0.1f, 1, 0.01f, "Share left when crouched"))
            .field("Spread Settles", &S::spreadSettle, range(1, 30, 0.1f, "Degrees a second"))
            .field("Sprint To Fire", &S::sprintToFire, range(0, 1, 0.01f, "s"))
            .field("Gun Kick", &S::kick, range(0, 0.2f, 0.002f, "m"))
            .field("Gun Kick Time", &S::kickTime, range(0.02f, 0.5f, 0.01f, "s"));
    });
}

const ComponentInfo& reloadInfo() {
    using R = ReloadTuning;
    return describe<R>("Reload", [](ComponentBuilder<R>& b) {
        b.field("New Reload", &R::fresh)
            .field("Seated Magazine Counts", &R::seatedCounts)
            .field("Broken Off Keeps Its Time", &R::keepsTime);
    });
}

const ComponentInfo& weaponInfo() {
    using W = WeaponTuning;
    return describe<W>("Weapon", [](ComponentBuilder<W>& b) {
        b.field("Damage", &W::damage, range(1, 200, 0.5f, "Per bullet or pellet"))
            .field("Pellets", &W::pellets, range(1, 24, 1))
            .field("Steps Between Shots", &W::stepsBetweenShots, range(1, 120, 1, "Sixtieths of a second"))
            .field("Automatic", &W::automatic)
            .field("Magazine", &W::magazine, range(1, 150, 1))
            .field("Reload", &W::reload, range(0.1f, 6, 0.05f, "s, or s for each shell"))
            .field("Reload From Empty", &W::reloadEmpty, range(0.1f, 6, 0.05f, "s"))
            .field("Shell By Shell", &W::shellByShell)
            .field("Bullet Speed", &W::bulletSpeed, range(20, 1000, 5, "m/s"))
            .field("Bullet Drop", &W::bulletDrop, range(0, 4, 0.05f, "Times gravity"))
            .field("Full Damage To", &W::falloffStart, range(0, 300, 1, "m"))
            .field("Least Damage From", &W::falloffEnd, range(0, 300, 1, "m"))
            .field("Least Damage", &W::falloffDamage, range(0, 1, 0.01f, "Share"))
            .field("Damage To Plates", &W::plateDamage, range(0, 4, 0.05f, "Share"))
            .field("Time To Aim", &W::aimTime, range(0.02f, 1, 0.01f, "s"))
            .field("Hip Spread", &W::hipSpread, range(0, 12, 0.05f, "Degrees"))
            .field("Aimed Spread", &W::aimSpread, range(0, 12, 0.01f, "Degrees"))
            .field("Spread Per Shot", &W::spreadPerShot, range(0, 5, 0.01f, "Degrees"))
            .field("Most Aimed Spread", &W::aimSpreadMax, range(0, 12, 0.05f, "Degrees"))
            .field("Recoil Up", &W::recoilUp, range(0, 10, 0.05f, "Degrees a shot"))
            .field("Recoil Sideways", &W::recoilSide, range(0, 5, 0.05f, "Degrees either side"))
            .field("Heard From", &W::noise, range(0, 400, 5, "m"))
            .field("Swap Time", &W::swapTime, range(0.05f, 2, 0.01f, "s"));
    });
}

const ComponentInfo& robotsInfo() {
    using R = RobotTuning;
    return describe<R>("Robots", [](ComponentBuilder<R>& b) {
        b.field("Drover Patrol Speed", &R::droverPatrol, range(0.2f, 8, 0.05f, "m/s"))
            .field("Drover Fight Speed", &R::droverFight, range(0.2f, 10, 0.05f, "m/s"))
            .field("Drover Dash Speed", &R::droverDash, range(0.2f, 12, 0.05f, "m/s, after two bursts"))
            .field("Drover Speed While Firing", &R::droverFiring, range(0, 6, 0.05f, "m/s"))
            .field("Drover Turns", &R::droverTurn, range(5, 360, 1, "Degrees a second"))
            .field("Turret Turns", &R::turretTurn, range(5, 360, 1, "Degrees a second"))
            .field("Gun Up", &R::gunUp, range(0, 80, 1, "Degrees"))
            .field("Gun Down", &R::gunDown, range(0, 80, 1, "Degrees"))
            .field("Louvres Open For", &R::ventTime, range(0.2f, 15, 0.1f, "s after two bursts"))
            .field("Patrol Stop", &R::patrolStop, range(0, 30, 0.5f, "s, with the louvres open"))
            .field("Senses You Within", &R::droverSenses, range(0, 30, 0.5f, "m all round, unless you crouch"))
            .field("Sight Without Its Mast", &R::droverBlind, range(0, 100, 1, "m"))
            .field("Drover Keeps From", &R::droverNear, range(2, 40, 0.5f, "m"))
            .field("Drover Keeps Within", &R::droverFar, range(4, 60, 0.5f, "m"))
            .field("Sight Range", &R::droverSightRange, range(5, 100, 1, "m"))
            .field("Sight Cone", &R::droverSightCone, range(20, 360, 1, "Degrees"))
            .field("Notice Time Close", &R::noticeNear, range(0.05f, 5, 0.05f, "s at 5 m"))
            .field("Notice Time Far", &R::noticeFar, range(0.05f, 10, 0.05f, "s at the end of its sight"))
            .field("Leaves Early", &R::leavesEarly, range(0, 300, 5, "s before the tide is at its hull. 0 is the design's rule"))
            .field("Attacks A Second", &R::attacksPerSecond, range(0, 10, 1, "How many robots may start one; 0 is all of them"))
            .field("Burst Shots", &R::burstShots, range(1, 30, 1))
            .field("Burst Damage", &R::burstDamage, range(0, 100, 0.5f, "Each shot"))
            .field("Burst Takes", &R::burstTime, range(0, 2, 0.01f, "s from its first shot to its last"))
            .field("Burst Every", &R::burstEvery, range(0.5f, 6, 0.05f, "s"))
            .field("Burst Warning", &R::burstWarning, range(0, 2, 0.05f, "s"))
            .field("Aim Lag", &R::aimLag, range(0, 1, 0.01f, "Seconds ago you were where it aims"))
            .field("Aim Lead", &R::aimLead, range(0, 1, 0.05f, "0 aims where you were, 1 also follows how you were moving"))
            .field("Robot Bullet Speed", &R::robotBulletSpeed, range(10, 400, 5, "m/s"))
            .field("Robot Spread", &R::robotSpread, range(0, 8, 0.05f, "Degrees"))
            .field("Curious Time", &R::curiousTime, range(1, 30, 0.5f, "s"))
            .field("Lose Sight Time", &R::loseSightTime, range(0.5f, 30, 0.5f, "s"))
            .field("Search Time", &R::searchTime, range(1, 60, 0.5f, "s"))
            .field("Chase", &R::chase, range(0, 80, 1, "m a machine leaves its own ground for, after you"))
            .field("Ram Speed", &R::ramSpeed, range(1, 12, 0.05f, "m/s with the gun gone"))
            .field("Ram Damage", &R::ramDamage, range(0, 100, 1))
            .field("Ram Warning", &R::ramWarning, range(0, 3, 0.05f, "s"))
            .field("Rest After A Ram", &R::ramRest, range(0, 10, 0.1f, "s, with the louvres open"))
            .field("Drover Core", &R::droverCore, range(10, 1000, 5))
            .field("Nose Plate", &R::nosePlate, range(5, 500, 5))
            .field("Side Plate", &R::sidePlate, range(5, 500, 5))
            .field("Louvres", &R::louvrePlate, range(5, 500, 5, "Armour while shut"))
            .field("Turret Plate", &R::turretPlate, range(5, 500, 5))
            .field("Drover Gun", &R::droverGun, range(5, 500, 5))
            .field("Sensor Mast", &R::droverMast, range(5, 500, 5))
            .field("Drover Wheel", &R::droverWheel, range(5, 500, 5))
            .field("Speed With A Wheel Gone", &R::oneWheelGone, range(0, 1, 0.01f, "Share"))
            .field("Speed With More Gone", &R::moreWheelsGone, range(0, 1, 0.01f, "Share"))
            .field("Bulwark Core", &R::bulwarkCore, range(5, 5000, 5))
            .field("Bulwark Front Tiles", &R::bulwarkFront, range(5, 2000, 5, "All of them"))
            .field("Bulwark Side Tiles", &R::bulwarkSide, range(5, 2000, 5, "Each side, hull and turret"))
            .field("Bulwark Louvres", &R::bulwarkLouvre, range(5, 2000, 5, "Each set"))
            .field("Bulwark Rail Gun", &R::bulwarkGun, range(5, 2000, 5))
            .field("Bulwark Sight", &R::bulwarkSight, range(5, 2000, 5))
            .field("Bulwark Wheel", &R::bulwarkWheel, range(5, 2000, 5))
            .field("Bulwark Patrol Speed", &R::bulwarkPatrol, range(0, 10, 0.05f, "m/s"))
            .field("Bulwark Fight Speed", &R::bulwarkFight, range(0, 10, 0.05f, "m/s"))
            .field("Bulwark Loses Per Wheel", &R::bulwarkPerWheel, range(0, 1, 0.01f, "Share of its speed"))
            .field("Bulwark Turns", &R::bulwarkTurn, range(1, 360, 1, "degrees/s"))
            .field("Bulwark Turret Turns", &R::bulwarkTurret, range(1, 360, 1, "degrees/s"))
            .field("Bulwark Keeps From", &R::bulwarkNear, range(0, 60, 0.5f, "m"))
            .field("Bulwark Keeps Within", &R::bulwarkFar, range(5, 100, 0.5f, "m"))
            .field("Bulwark Sees You At", &R::bulwarkSees, range(5, 150, 1, "m"))
            .field("Bulwark Ram Speed", &R::bulwarkRamSpeed, range(0, 20, 0.1f, "m/s"))
            .field("Bulwark Ram Damage", &R::bulwarkRamDamage, range(0, 200, 1))
            .field("Bulwark Ram Warning", &R::bulwarkRamWarning, range(0, 5, 0.05f, "s"))
            .field("Bulwark Stands After A Crash", &R::bulwarkCrash, range(0, 10, 0.1f, "s"))
            .field("Rail Damage", &R::railDamage, range(0, 300, 1))
            .field("Rail Reach", &R::railReach, range(5, 500, 1, "m"))
            .field("Rail Charge", &R::railCharge, range(0, 6, 0.05f, "s"))
            .field("Rail Line Freezes", &R::railFreeze, range(0, 3, 0.05f, "s before the shot"))
            .field("Rail Line Freezes, No Sight", &R::railFreezeBlind, range(0, 3, 0.05f, "s before the shot"))
            .field("Rail Every", &R::railEvery, range(1, 30, 0.1f, "s from shot to shot"))
            .field("Radiators Open For", &R::railVent, range(0, 15, 0.1f, "s after each shot"))
            .field("Shells After", &R::shellsAfter, range(0, 30, 0.1f, "s out of its sight"))
            .field("Shells Every", &R::shellsEvery, range(1, 60, 0.5f, "s"))
            .field("Shells Within", &R::shellReach, range(5, 150, 1, "m"))
            .field("Shell Damage", &R::shellDamage, range(0, 300, 1))
            .field("Shell Radius", &R::shellRadius, range(0.5f, 15, 0.1f, "m"))
            .field("Lark Core", &R::larkCore, range(5, 500, 5))
            .field("Lark Fan", &R::larkFan, range(5, 500, 5))
            .field("Lark Sees You At", &R::larkSees, range(5, 100, 1, "m"))
            .field("Lark Notice Time", &R::larkNotice, range(0.05f, 10, 0.05f, "s, twice that when you crouch"))
            .field("Lark Lowest", &R::larkLow, range(2, 20, 0.1f, "m up"))
            .field("Lark Highest", &R::larkHigh, range(2, 30, 0.1f, "m up, and where it circles you"))
            .field("Lark Circles At", &R::larkSpeed, range(1, 20, 0.1f, "m/s"))
            .field("Lark Dives Every", &R::larkEvery, range(1, 30, 0.1f, "s from the end of one run"))
            .field("Lark Warning", &R::larkWarning, range(0, 3, 0.05f, "s"))
            .field("Lark Dive Speed", &R::larkDiveSpeed, range(2, 30, 0.1f, "m/s"))
            .field("Lark Dives To", &R::larkDive, range(2, 20, 0.1f, "m up"))
            .field("Lark Climbs To", &R::larkClimb, range(2, 30, 0.1f, "m up"))
            .field("Lark Shot Pairs", &R::larkPairs, range(1, 40, 1, "One a metre of ground"))
            .field("Lark Damage", &R::larkDamage, range(0, 50, 0.5f, "Each shot"))
            .field("Picker Core", &R::pickerCore, range(5, 500, 5))
            .field("Picker Emitters", &R::pickerEmitter, range(5, 500, 5, "Each side"))
            .field("Picker Wheel", &R::pickerWheel, range(5, 500, 5))
            .field("Picker Run Speed", &R::pickerRun, range(1, 12, 0.05f, "m/s"))
            .field("Picker Crawls At", &R::pickerCrawl, range(0, 12, 0.05f, "m/s, a wheel short"))
            .field("Picker Sees You At", &R::pickerSees, range(2, 60, 0.5f, "m"))
            .field("Picker Notice Time", &R::pickerNotice, range(0.05f, 10, 0.05f, "s, twice that when you crouch"))
            .field("Picker Stops At", &R::pickerStops, range(1, 20, 0.1f, "m from you, to fire"))
            .field("Picker Warning", &R::pickerWarning, range(0, 3, 0.05f, "s"))
            .field("Picker Drives Off For", &R::pickerAway, range(0, 10, 0.1f, "s"))
            .field("Picker Ram Damage", &R::pickerRam, range(0, 100, 1, "Without its emitters"))
            .field("Pulse Damage", &R::pulseDamage, range(0, 50, 0.5f, "Each of six"))
            .field("Pulse Reach", &R::pulseReach, range(1, 40, 0.1f, "m: from how far off it fires; the shots fly on"))
            .field("Pulse Height", &R::pulseHeight, range(0.05f, 2, 0.01f, "m above the ground, the middle slots: jump it"))
            .field("Pulse Speed", &R::pulseSpeed, range(2, 100, 0.5f, "m/s"))
            .field("Pulse Width", &R::pulseWidth, range(0, 2, 0.01f, "m, side to side"));
    });
}

const ComponentInfo& healthInfo() {
    using H = HealthTuning;
    return describe<H>("Health", [](ComponentBuilder<H>& b) {
        b.field("Your Health", &H::health, range(10, 1000, 5))
            .field("Bandage Heals", &H::bandageHeals, range(1, 1000, 1, "Health, spread over the time it takes"))
            .field("Bandage Time", &H::bandageTime, range(0.2f, 15, 0.05f, "s"))
            .field("Bandages At Start", &H::bandagesAtStart, range(0, 20, 1))
            .field("Bandages You Can Carry", &H::bandagesMost, range(0, 20, 1))
            .field("Bandages Come Back", &H::bandageReturns, range(1, 300, 1, "s after you pick one up (test yard only)"))
            .field("Stim Time", &H::stimTime, range(0.1f, 10, 0.05f, "s"));
    });
}

} // namespace

const char* weaponName(int id) {
    static constexpr const char* names[] = {"HALYARD", "SCUPPER", "BODKIN", "GAFF", "SPRAT", "FID", "LONGSHORE", "WINDLASS", "DONKEY", "KEELSON", "BOLLARD", "KEDGE"};
    static_assert(std::size(names) == kWeaponCount);
    return id >= 0 && id < kWeaponCount ? names[id] : "";
}

const char* weaponItem(int id) {
    static constexpr const char* items[] = {"halyard", "scupper", "bodkin", "gaff", "sprat", "fid", "longshore", "windlass", "donkey", "keelson", "bollard", "kedge"};
    static_assert(std::size(items) == kWeaponCount);
    return id >= 0 && id < kWeaponCount ? items[id] : "";
}

int weaponOf(std::string_view item) {
    for (int i = 0; i < kWeaponCount; ++i)
        if (item == weaponItem(i)) return i;
    return -1;
}

Tuning::Tuning() {
    WeaponTuning& s = weapons[kScupper];
    s.damage = 9.0f;
    s.pellets = 9;
    s.stepsBetweenShots = 54;
    s.automatic = false;
    s.magazine = 6;
    s.reload = s.reloadEmpty = 2.4f;
    s.bulletSpeed = 300.0f;
    s.falloffStart = 10.0f;
    s.falloffEnd = 22.0f;
    s.falloffDamage = 0.3f;
    s.plateDamage = 1.4f;
    s.aimTime = 0.24f;
    s.hipSpread = 3.0f;
    s.aimSpread = 2.4f;
    s.spreadPerShot = 0.0f;
    s.aimSpreadMax = 2.4f;
    s.recoilUp = 3.2f;
    s.recoilSide = 0.6f;
    s.noise = 150.0f;
    WeaponTuning& p = weapons[kBodkin];
    p.damage = 20.0f;
    p.stepsBetweenShots = 12;
    p.automatic = false;
    p.magazine = 12;
    p.reload = p.reloadEmpty = 1.5f;
    p.bulletSpeed = 340.0f;
    p.falloffStart = 25.0f;
    p.falloffEnd = 50.0f;
    p.falloffDamage = 0.6f;
    p.plateDamage = 0.5f;
    p.aimTime = 0.16f;
    p.hipSpread = 1.8f;
    p.aimSpread = 0.25f;
    p.spreadPerShot = 0.5f;
    p.aimSpreadMax = 2.0f;
    p.recoilUp = 1.1f;
    p.recoilSide = 0.3f;
    p.noise = 110.0f;
    p.swapTime = 0.30f;
    // A proposal of 23 December 2026: nobody has played or confirmed the line-up or a number of it.
    weapons[kGaff] = {.damage = 32.0f, .pellets = 1, .stepsBetweenShots = 22, .automatic = false, .magazine = 8, .reload = 2.0f,
                      .reloadEmpty = 2.4f, .bulletSpeed = 480.0f, .falloffStart = 50.0f, .falloffEnd = 100.0f, .falloffDamage = 0.7f, .plateDamage = 0.6f,
                      .aimTime = 0.22f, .hipSpread = 3.0f, .aimSpread = 0.1f, .spreadPerShot = 0.5f, .aimSpreadMax = 1.2f,
                      .recoilUp = 1.5f, .recoilSide = 0.3f, .noise = 170.0f, .swapTime = 0.4f};
    weapons[kSprat] = {.damage = 12.0f, .pellets = 1, .stepsBetweenShots = 4, .automatic = true, .magazine = 32, .reload = 1.7f,
                      .reloadEmpty = 2.0f, .bulletSpeed = 340.0f, .falloffStart = 15.0f, .falloffEnd = 35.0f, .falloffDamage = 0.5f, .plateDamage = 0.35f,
                      .aimTime = 0.16f, .hipSpread = 2.6f, .aimSpread = 0.5f, .spreadPerShot = 0.2f, .aimSpreadMax = 2.4f,
                      .recoilUp = 0.4f, .recoilSide = 0.35f, .noise = 130.0f, .swapTime = 0.3f};
    weapons[kFid] = {.damage = 44.0f, .pellets = 1, .stepsBetweenShots = 24, .automatic = false, .magazine = 6, .reload = 1.9f,
                      .reloadEmpty = 1.9f, .bulletSpeed = 360.0f, .falloffStart = 25.0f, .falloffEnd = 50.0f, .falloffDamage = 0.6f, .plateDamage = 1.0f,
                      .aimTime = 0.2f, .hipSpread = 2.4f, .aimSpread = 0.3f, .spreadPerShot = 0.9f, .aimSpreadMax = 2.4f,
                      .recoilUp = 2.6f, .recoilSide = 0.5f, .noise = 160.0f, .swapTime = 0.35f};
    weapons[kLongshore] = {.damage = 64.0f, .pellets = 1, .stepsBetweenShots = 45, .automatic = false, .magazine = 6, .reload = 3.0f,
                      .reloadEmpty = 3.4f, .bulletSpeed = 800.0f, .falloffStart = 120.0f, .falloffEnd = 200.0f, .falloffDamage = 0.8f, .plateDamage = 0.9f,
                      .aimTime = 0.38f, .hipSpread = 5.0f, .aimSpread = 0.03f, .spreadPerShot = 0.6f, .aimSpreadMax = 1.5f,
                      .recoilUp = 3.6f, .recoilSide = 0.5f, .noise = 240.0f, .swapTime = 0.6f};
    weapons[kWindlass] = {.damage = 8.0f, .pellets = 6, .stepsBetweenShots = 18, .automatic = true, .magazine = 12, .reload = 3.2f,
                      .reloadEmpty = 3.6f, .bulletSpeed = 300.0f, .falloffStart = 8.0f, .falloffEnd = 20.0f, .falloffDamage = 0.3f, .plateDamage = 1.1f,
                      .aimTime = 0.28f, .hipSpread = 3.2f, .aimSpread = 2.4f, .spreadPerShot = 0.0f, .aimSpreadMax = 2.4f,
                      .recoilUp = 2.0f, .recoilSide = 0.6f, .noise = 170.0f, .swapTime = 0.6f};
    weapons[kDonkey] = {.damage = 26.0f, .pellets = 1, .stepsBetweenShots = 6, .automatic = true, .magazine = 80, .reload = 5.0f,
                      .reloadEmpty = 5.0f, .bulletSpeed = 420.0f, .falloffStart = 50.0f, .falloffEnd = 100.0f, .falloffDamage = 0.7f, .plateDamage = 1.1f,
                      .aimTime = 0.45f, .hipSpread = 2.4f, .aimSpread = 0.5f, .spreadPerShot = 0.1f, .aimSpreadMax = 1.8f,
                      .recoilUp = 0.5f, .recoilSide = 0.4f, .noise = 250.0f, .swapTime = 0.8f};
    weapons[kKeelson] = {.damage = 30.0f, .pellets = 1, .stepsBetweenShots = 12, .automatic = true, .magazine = 20, .reload = 2.8f,
                      .reloadEmpty = 3.3f, .bulletSpeed = 520.0f, .falloffStart = 60.0f, .falloffEnd = 120.0f, .falloffDamage = 0.7f, .plateDamage = 1.0f,
                      .aimTime = 0.32f, .hipSpread = 3.4f, .aimSpread = 0.12f, .spreadPerShot = 0.3f, .aimSpreadMax = 1.6f,
                      .recoilUp = 1.0f, .recoilSide = 0.4f, .noise = 220.0f, .swapTime = 0.6f};
    weapons[kBollard] = {.damage = 9.0f, .pellets = 10, .stepsBetweenShots = 66, .automatic = false, .magazine = 5, .reload = 2.8f,
                      .reloadEmpty = 2.8f, .bulletSpeed = 340.0f, .falloffStart = 18.0f, .falloffEnd = 35.0f, .falloffDamage = 0.4f, .plateDamage = 1.4f,
                      .aimTime = 0.32f, .hipSpread = 2.6f, .aimSpread = 0.9f, .spreadPerShot = 0.0f, .aimSpreadMax = 0.9f,
                      .recoilUp = 4.2f, .recoilSide = 0.7f, .noise = 190.0f, .swapTime = 0.55f};
    weapons[kKedge] = {.damage = 34.0f, .pellets = 1, .stepsBetweenShots = 18, .automatic = false, .magazine = 8, .reload = 1.7f,
                      .reloadEmpty = 1.7f, .bulletSpeed = 300.0f, .falloffStart = 25.0f, .falloffEnd = 50.0f, .falloffDamage = 0.6f, .plateDamage = 0.7f,
                      .aimTime = 0.18f, .hipSpread = 2.0f, .aimSpread = 0.2f, .spreadPerShot = 0.6f, .aimSpreadMax = 2.0f,
                      .recoilUp = 1.6f, .recoilSide = 0.4f, .noise = 40.0f, .swapTime = 0.32f};
}

std::vector<TuningSection> tuningSections(Tuning& t) {
    std::vector<TuningSection> out{{"movement", "Movement", &movementInfo(), &t.move},
                                   {"movement", "Camera", &cameraInfo(), &t.camera},
                                   {"movement", "Motion", &motionInfo(), &t.motion},
                                   {"movement", "Controls", &controlsInfo(), &t.controls},
                                   {"movement", "Health", &healthInfo(), &t.health},
                                   {"weapons", "Shooting", &shootingInfo(), &t.shooting},
                                   {"weapons", "Reloading", &reloadInfo(), &t.reload}};
    for (int i = 0; i < kWeaponCount; ++i)
        out.push_back({"weapons", weaponName(i), &weaponInfo(), &t.weapons[static_cast<size_t>(i)]});
    out.push_back({"robots", "Robots", &robotsInfo(), &t.robots});
    out.push_back({"robots", "Locker", &lockerInfo(), &t.locker});
    out.push_back({"robots", "Gantry", &gantryInfo(), &t.gantry});
    out.push_back({"robots", "Skua", &skuaInfo(), &t.skua});
    out.push_back({"robots", "Rookery", &rookeryInfo(), &t.rookery});
    out.push_back({"robots", "Lurcher", &lurcherInfo(), &t.lurcher});
    out.push_back({"robots", "Mantlet", &mantletInfo(), &t.mantlet});
    out.push_back({"robots", "Bailiff", &bailiffInfo(), &t.bailiff});
    out.push_back({"robots", "Heron", &heronInfo(), &t.heron});
    out.push_back({"robots", "Gannet", &gannetInfo(), &t.gannet});
    out.push_back({"robots", "Urchin", &urchinInfo(), &t.urchin});
    out.push_back({"robots", "Conger", &congerInfo(), &t.conger});
    out.push_back({"gadgets", "Hearing", &hearingInfo(), &t.hearing});
    out.push_back({"gadgets", "Gadgets", &gadgetsInfo(), &t.gadgets});
    out.push_back({"gadgets", "Line Gun", &lineGunInfo(), &t.lineGun});
    return out;
}

bool parseTuning(Tuning& t, const std::string& file, const std::string& text, std::string* error) {
    const Json j = Json::parse(text, nullptr, false, true); // comments allowed
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "data/" + file + ".json is not valid JSON, so it was not applied";
        return false;
    }
    for (const TuningSection& s : tuningSections(t))
        if (file == s.file && j.contains(s.name) && j[s.name].is_object()) {
            fieldsFromJson(*s.info, s.data, j[s.name], {});
            // The sliders' ranges hold for the files too: a 0 typed by mistake can't divide anything.
            for (const Field& f : s.info->fields) {
                if (!f.hasRange()) continue;
                if (f.type == FieldType::Float) f.as<float>(s.data) = math::clamp(f.as<float>(s.data), f.min, f.max);
                if (f.type == FieldType::Int) f.as<int>(s.data) = math::clamp(f.as<int>(s.data), static_cast<int>(f.min), static_cast<int>(f.max));
            }
        }
    return true;
}

std::string writeTuning(Tuning& t, const std::string& file) {
    Json j = Json::object();
    for (const TuningSection& s : tuningSections(t)) {
        if (file != s.file) continue;
        Json values = Json::object();
        fieldsToJson(*s.info, s.data, values, {});
        j[s.name] = std::move(values);
    }
    return j.dump(2) + "\n";
}

bool loadTuning(Tuning& t) {
    bool ok = true;
    for (const char* file : {"movement", "weapons", "robots", "gadgets"}) {
        const auto text = assets::readText(std::string("data/") + file + ".json");
        if (!text) continue;
        std::string error;
        if (!parseTuning(t, file, *text, &error)) {
            SD_WARN("{}", error);
            ok = false;
        }
    }
    return ok;
}

} // namespace wl
