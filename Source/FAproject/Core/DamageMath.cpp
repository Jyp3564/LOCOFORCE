#include "Core/DamageMath.h"
#include "Core/EFPTuning.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace EFPDamageMath
{
	float CollisionDamage(float Impulse, float Threshold, float Scale)
	{
		return Impulse <= Threshold ? 0.f : (Impulse - Threshold) * Scale;
	}

	float AreaDamage(float CenterDamage, float Distance, float Radius)
	{
		if (Radius <= 0.f || Distance >= Radius) return 0.f;
		return CenterDamage * (1.f - FMath::Max(0.f, Distance) / Radius);
	}

	FKickHit ResolveKick(float Power, float RemainingDurability)
	{
		if (Power >= RemainingDurability)
			return { true, Power - RemainingDurability, RemainingDurability };
		return { false, 0.f, Power };
	}

	float GaugeValue(float DistanceIntoZone, float ZoneLength)
	{
		return ZoneLength <= 0.f ? 1.f : FMath::Clamp(DistanceIntoZone / ZoneLength, 0.f, 1.f);
	}

	float GaugePingPong(float Elapsed, float Sweep)
	{
		if (Sweep <= 0.f) return 1.f;
		const float P = FMath::Fmod(FMath::Max(0.f, Elapsed), 2.f * Sweep) / Sweep;
		return P <= 1.f ? P : 2.f - P;
	}

	float AltitudeMultiplier(float Altitude, float MinMult, float NeutralAltitude, float HighAltitude, float MaxMult)
	{
		if (Altitude <= NeutralAltitude)
		{
			const float T = NeutralAltitude <= 0.f ? 1.f : FMath::Clamp(Altitude / NeutralAltitude, 0.f, 1.f);
			return FMath::Lerp(MinMult, 1.f, T);
		}
		const float Span = FMath::Max(0.01f, HighAltitude - NeutralAltitude);
		return FMath::Lerp(1.f, MaxMult, FMath::Clamp((Altitude - NeutralAltitude) / Span, 0.f, 1.f));
	}

	EGaugeGrade GaugeGradeFor(float Value, float Good, float Perfect)
	{
		return Value >= Perfect ? EGaugeGrade::Perfect : Value >= Good ? EGaugeGrade::Good : EGaugeGrade::Normal;
	}
}

float FEFPTuning::AltitudeMultiplier(float Altitude) const
{
	return EFPDamageMath::AltitudeMultiplier(Altitude, AltitudeMinMultiplier, AltitudeNeutral, AltitudeHigh, AltitudeMaxMultiplier);
}

EGaugeGrade FEFPTuning::GradeFor(float GaugeValue) const
{
	return EFPDamageMath::GaugeGradeFor(GaugeValue, GoodThreshold, PerfectThreshold);
}

const FEFPTuning& FEFPTuning::Get()
{
	static const FEFPTuning Instance = []
	{
		FEFPTuning T;
#if !UE_BUILD_SHIPPING
		// Dev: -EFPTune=KatanaHoldTime=0.4;KatanaCamSide=5 tries the katana cut's staging and look without a rebuild
		// (presentation numbers only; tests never pass it).
		FString List;
		if (FParse::Value(FCommandLine::Get(), TEXT("EFPTune="), List, false))
		{
			const TMap<FString, float*> Floats = {
				{ TEXT("ZoneGlowIntensity"), &T.ZoneGlowIntensity }, { TEXT("ZoneGlowHeight"), &T.ZoneGlowHeight },
				{ TEXT("ZoneGlowFlat"), &T.ZoneGlowFlat }, { TEXT("ZoneGlowHalo"), &T.ZoneGlowHalo },
				{ TEXT("KatanaTrailGap"), &T.KatanaTrailGap }, { TEXT("KatanaTrailWidth"), &T.KatanaTrailWidth },
				{ TEXT("KatanaTrailLife"), &T.KatanaTrailLife }, { TEXT("KatanaTrailSweepTime"), &T.KatanaTrailSweepTime },
				{ TEXT("KatanaTrailOvershoot"), &T.KatanaTrailOvershoot }, { TEXT("KatanaTrailBulge"), &T.KatanaTrailBulge },
				{ TEXT("KatanaHitScale"), &T.KatanaHitScale }, { TEXT("KatanaTrailSword"), &T.KatanaTrailSword },
				{ TEXT("KatanaHitCameraOffset"), &T.KatanaHitCameraOffset },
				{ TEXT("KatanaHoldTime"), &T.KatanaHoldTime }, { TEXT("KatanaCamInTime"), &T.KatanaCamInTime },
				{ TEXT("KatanaCamWhipTime"), &T.KatanaCamWhipTime }, { TEXT("KatanaCamSide"), &T.KatanaCamSide },
				{ TEXT("KatanaCamBack"), &T.KatanaCamBack }, { TEXT("KatanaCamUp"), &T.KatanaCamUp },
				{ TEXT("KatanaCamSpread"), &T.KatanaCamSpread }, { TEXT("KatanaCamFocus"), &T.KatanaCamFocus },
				{ TEXT("KatanaCamFov"), &T.KatanaCamFov }, { TEXT("KatanaCamPush"), &T.KatanaCamPush },
				{ TEXT("KatanaFollowBack"), &T.KatanaFollowBack }, { TEXT("KatanaFollowUp"), &T.KatanaFollowUp },
				{ TEXT("KatanaFollowSide"), &T.KatanaFollowSide }, { TEXT("KatanaFollowFov"), &T.KatanaFollowFov },
				{ TEXT("KatanaReleaseShake"), &T.KatanaReleaseShake },
				{ TEXT("KatanaSnapTurn"), &T.KatanaSnapTurn }, { TEXT("KatanaSnapTime"), &T.KatanaSnapTime },
				{ TEXT("AttackCamUp"), &T.AttackCamUp }, { TEXT("KatanaHitFlareScreenLength"), &T.KatanaHitFlareScreenLength }, { TEXT("KatanaHitFlareScreenWidth"), &T.KatanaHitFlareScreenWidth },
				{ TEXT("KatanaImpactVolume"), &T.KatanaImpactVolume },
				{ TEXT("KatanaSlowScale"), &T.KatanaSlowScale }, { TEXT("KatanaSlowTime"), &T.KatanaSlowTime },
				{ TEXT("KatanaEndStrikeAt"), &T.KatanaEndStrikeAt }, { TEXT("KatanaComboStrikeAt"), &T.KatanaComboStrikeAt },
				{ TEXT("KatanaSwingTrailFromX"), &T.KatanaSwingTrailFromX }, { TEXT("KatanaSwingTrailLife"), &T.KatanaSwingTrailLife },
				{ TEXT("KatanaSwingTrailIntensity"), &T.KatanaSwingTrailIntensity }, { TEXT("KatanaSwingTrailOpacity"), &T.KatanaSwingTrailOpacity },
				{ TEXT("SelectSeatIn"), &T.SelectSeatIn }, { TEXT("SelectWideOffWall"), &T.SelectWideOffWall },
				{ TEXT("SelectWideUp"), &T.SelectWideUp }, { TEXT("SelectWideLookUp"), &T.SelectWideLookUp }, { TEXT("SelectWideFov"), &T.SelectWideFov },
				{ TEXT("SelectCloseBack"), &T.SelectCloseBack }, { TEXT("SelectCloseSide"), &T.SelectCloseSide }, { TEXT("SelectCloseCamDrop"), &T.SelectCloseCamDrop },
				{ TEXT("SelectCloseLookDrop"), &T.SelectCloseLookDrop }, { TEXT("SelectCloseFov"), &T.SelectCloseFov }, { TEXT("SelectCamEase"), &T.SelectCamEase },
				{ TEXT("SelectLampCandela"), &T.SelectLampCandela }, { TEXT("SelectLegSwapBlend"), &T.SelectLegSwapBlend }, { TEXT("SelectGrandmaSmile"), &T.SelectGrandmaSmile }, { TEXT("SelectGrandmaWince"), &T.SelectGrandmaWince }, { TEXT("DeckTurnVolume"), &T.DeckTurnVolume }, { TEXT("DeckTurnStopVolume"), &T.DeckTurnStopVolume }, { TEXT("DeckTurnStartVolume"), &T.DeckTurnStartVolume }, { TEXT("AttackCueVolume"), &T.AttackCueVolume }, { TEXT("GaugeHumVolume"), &T.GaugeHumVolume }, { TEXT("BlinkHold"), &T.BlinkHold },
				{ TEXT("ForgeCamDist"), &T.ForgeCamDist }, { TEXT("ForgeCamPitch"), &T.ForgeCamPitch }, { TEXT("ForgeCamYaw"), &T.ForgeCamYaw }, { TEXT("ForgeCamRoll"), &T.ForgeCamRoll },
				{ TEXT("ForgeLookX"), &T.ForgeLookX }, { TEXT("ForgeLookY"), &T.ForgeLookY }, { TEXT("ForgeLookUp"), &T.ForgeLookUp }, { TEXT("ForgeFov"), &T.ForgeFov },
				{ TEXT("AuraKatanaPitch"), &T.AuraKatanaPitch }, { TEXT("AuraGlowRadius"), &T.AuraGlowRadius }, { TEXT("AuraGlowUp"), &T.AuraGlowUp }, { TEXT("AuraGlowIntensity"), &T.AuraGlowIntensity }, { TEXT("AuraGlowSplit"), &T.AuraGlowSplit }, { TEXT("AuraGlowSplitBlend"), &T.AuraGlowSplitBlend }, { TEXT("AuraGlowFlightWidth"), &T.AuraGlowFlightWidth }, { TEXT("AuraGlowFlightMinScreen"), &T.AuraGlowFlightMinScreen }, { TEXT("AuraGlowFlightMinPerLevel"), &T.AuraGlowFlightMinPerLevel }, { TEXT("AuraGlowFlightEdge"), &T.AuraGlowFlightEdge }, { TEXT("AuraGlowFlightWaver"), &T.AuraGlowFlightWaver }, { TEXT("AuraGlowFlightBright"), &T.AuraGlowFlightBright }, { TEXT("AuraGlowFlightFill"), &T.AuraGlowFlightFill }, { TEXT("AuraGlowFlightTint"), &T.AuraGlowFlightTint }, { TEXT("AuraGlowTint"), &T.AuraGlowTint }, { TEXT("AuraGlowFill"), &T.AuraGlowFill }, { TEXT("AuraGlowWaver"), &T.AuraGlowWaver }, { TEXT("AuraGlowRiseSpeed"), &T.AuraGlowRiseSpeed }, { TEXT("ForgeNpcLook"), &T.ForgeNpcLook }, { TEXT("ForgeNpcBehind"), &T.ForgeNpcBehind }, { TEXT("ForgeNpcYaw"), &T.ForgeNpcYaw }, { TEXT("ForgeKatanaX"), &T.ForgeKatanaX }, { TEXT("ForgeKatanaRoll"), &T.ForgeKatanaRoll },
				{ TEXT("ForgeKatanaPitch"), &T.ForgeKatanaPitch }, { TEXT("ForgeKatanaYaw"), &T.ForgeKatanaYaw }, { TEXT("ForgeFootX"), &T.ForgeFootX }, { TEXT("ForgeFootUp"), &T.ForgeFootUp },
				{ TEXT("ForgeKickerX"), &T.ForgeKickerX }, { TEXT("ForgeKickerY"), &T.ForgeKickerY }, { TEXT("ForgeKickerYaw"), &T.ForgeKickerYaw }, { TEXT("ForgeKickPoseTime"), &T.ForgeKickPoseTime },
				{ TEXT("ForgeHammerLength"), &T.ForgeHammerLength }, { TEXT("ForgeHammerGrip"), &T.ForgeHammerGrip }, { TEXT("ForgeHammerPitch"), &T.ForgeHammerPitch },
				{ TEXT("ForgeHammerYaw"), &T.ForgeHammerYaw }, { TEXT("ForgeHammerRoll"), &T.ForgeHammerRoll }, { TEXT("ForgeHammerOffX"), &T.ForgeHammerOffX },
				{ TEXT("ForgeHammerOffY"), &T.ForgeHammerOffY }, { TEXT("ForgeHammerOffZ"), &T.ForgeHammerOffZ }, { TEXT("ForgeStrikeHeadUp"), &T.ForgeStrikeHeadUp },
				{ TEXT("ForgeStrikeAtX"), &T.ForgeStrikeAtX }, { TEXT("ForgeStrikeAtY"), &T.ForgeStrikeAtY }, { TEXT("ForgeStrikeBounce"), &T.ForgeStrikeBounce },
				{ TEXT("ForgeStrikeAgain"), &T.ForgeStrikeAgain }, { TEXT("ForgeStrikeBack"), &T.ForgeStrikeBack }, { TEXT("ForgeStrikeCockOut"), &T.ForgeStrikeCockOut },
				{ TEXT("ForgeStrikeCockFwd"), &T.ForgeStrikeCockFwd }, { TEXT("ForgeStrikeCockUp"), &T.ForgeStrikeCockUp }, { TEXT("ForgeStrikeCockTilt"), &T.ForgeStrikeCockTilt },
				{ TEXT("ForgeGripCurl"), &T.ForgeGripCurl }, { TEXT("ForgeGripThumb"), &T.ForgeGripThumb },
				{ TEXT("ForgeStrikeCockLean"), &T.ForgeStrikeCockLean }, { TEXT("ForgeStrikeHandOut"), &T.ForgeStrikeHandOut }, { TEXT("ForgeStrikeHandFwd"), &T.ForgeStrikeHandFwd }, { TEXT("ForgeStrikeHandDown"), &T.ForgeStrikeHandDown },
{ TEXT("ForgeStrikeBounceTurn"), &T.ForgeStrikeBounceTurn }, { TEXT("ForgeStrikeBounceUp"), &T.ForgeStrikeBounceUp },
				{ TEXT("ForgeStrikeElbowOut"), &T.ForgeStrikeElbowOut }, { TEXT("ForgeStrikeElbowFwd"), &T.ForgeStrikeElbowFwd }, { TEXT("ForgeStrikeElbowDown"), &T.ForgeStrikeElbowDown },
				{ TEXT("ForgeStrikeLeanBack"), &T.ForgeStrikeLeanBack }, { TEXT("ForgeStrikeLean"), &T.ForgeStrikeLean }, { TEXT("ForgeStrikeTwist"), &T.ForgeStrikeTwist },
				{ TEXT("ForgeStrikePitch"), &T.ForgeStrikePitch }, { TEXT("ForgeStrikeLowPitch"), &T.ForgeStrikeLowPitch }, { TEXT("ForgeStrikeLowVolume"), &T.ForgeStrikeLowVolume }, { TEXT("ForgeStrikeThudVolume"), &T.ForgeStrikeThudVolume }, { TEXT("ForgeStrikeThudPitch"), &T.ForgeStrikeThudPitch },
				{ TEXT("ForgeStrikeVolume"), &T.ForgeStrikeVolume }, { TEXT("ForgeHitScale"), &T.ForgeHitScale },
				{ TEXT("ForgeSparksScale"), &T.ForgeSparksScale }, { TEXT("ForgeSparksUp"), &T.ForgeSparksUp }, { TEXT("ForgeSparksStop"), &T.ForgeSparksStop },
				{ TEXT("ForgeStrikeRaise"), &T.ForgeStrikeRaise }, { TEXT("ForgeStrikeFall"), &T.ForgeStrikeFall },
				{ TEXT("CharKeyLux"), &T.CharKeyLux }, { TEXT("CharKeySide"), &T.CharKeySide }, { TEXT("CharKeyUp"), &T.CharKeyUp },
				{ TEXT("CharFillLux"), &T.CharFillLux }, { TEXT("CharFillSide"), &T.CharFillSide }, { TEXT("CharFillUp"), &T.CharFillUp },
				{ TEXT("CharRimLux"), &T.CharRimLux }, { TEXT("CharRimSide"), &T.CharRimSide }, { TEXT("CharRimUp"), &T.CharRimUp },
				{ TEXT("SpeedShockSpeed"), &T.SpeedShockSpeed }, { TEXT("SpeedShockDropOut"), &T.SpeedShockDropOut },
				{ TEXT("SpeedShockSpacing"), &T.SpeedShockSpacing }, { TEXT("SpeedShockBreakScale"), &T.SpeedShockBreakScale },
				{ TEXT("SpeedShockScale"), &T.SpeedShockScale }, { TEXT("SpeedShockLead"), &T.SpeedShockLead }, { TEXT("SpeedShockAhead"), &T.SpeedShockAhead },
				{ TEXT("SpeedBreakVolume"), &T.SpeedBreakVolume }, { TEXT("SpeedRingVolume"), &T.SpeedRingVolume },
				{ TEXT("VaporLineWidth"), &T.VaporLineWidth }, { TEXT("VaporLineLifetime"), &T.VaporLineLifetime },
				{ TEXT("VaporWispGrow"), &T.VaporWispGrow }, { TEXT("KickStoneDurability"), &T.KickStoneDurability },
				{ TEXT("UpgradePowerPerLevel"), &T.UpgradePowerPerLevel }, { TEXT("UpgradeShockPerLevel"), &T.UpgradeShockPerLevel }, { TEXT("UpgradePushPerLevel"), &T.UpgradePushPerLevel },
				{ TEXT("UpgradeContactPerLevel"), &T.UpgradeContactPerLevel }, { TEXT("UpgradeDepthPerLevel"), &T.UpgradeDepthPerLevel }, { TEXT("UpgradeBladePerLevel"), &T.UpgradeBladePerLevel },
				{ TEXT("UpgradeFxPerLevel"), &T.UpgradeFxPerLevel }, { TEXT("UpgradeFxRefLevel"), &T.UpgradeFxRefLevel }, { TEXT("VaporWispSpacing"), &T.VaporWispSpacing }, { TEXT("VaporWispOpacity"), &T.VaporWispOpacity },
				{ TEXT("VaporWispNear"), &T.VaporWispNear }, { TEXT("VaporWispFar"), &T.VaporWispFar }, { TEXT("VaporShade"), &T.VaporShade },
				{ TEXT("VaporSpeedMin"), &T.VaporSpeedMin }, { TEXT("VaporSpeedFull"), &T.VaporSpeedFull },
				{ TEXT("VaporMistRate"), &T.VaporMistRate }, { TEXT("VaporMistLife"), &T.VaporMistLife },
				{ TEXT("VaporMistSize"), &T.VaporMistSize }, { TEXT("VaporMistGrow"), &T.VaporMistGrow },
				{ TEXT("VaporMistDrift"), &T.VaporMistDrift }, { TEXT("VaporMistSpread"), &T.VaporMistSpread },
				{ TEXT("VaporMistOpacity"), &T.VaporMistOpacity }, { TEXT("VaporMistBrightness"), &T.VaporMistBrightness },
				{ TEXT("VaporBlurAmount"), &T.VaporBlurAmount }, { TEXT("VaporBlurMax"), &T.VaporBlurMax },
				{ TEXT("TitleStartSpeed"), &T.TitleStartSpeed }, { TEXT("TitleTrainSpeed"), &T.TitleTrainSpeed }, { TEXT("TitleDiveSpeed"), &T.TitleDiveSpeed },
				{ TEXT("TitlePullSpeed"), &T.TitlePullSpeed }, { TEXT("TitleLoopSpeed"), &T.TitleLoopSpeed }, { TEXT("TitleSlalomTurn"), &T.TitleSlalomTurn },
				{ TEXT("TitleDiveAngle"), &T.TitleDiveAngle }, { TEXT("TitleSkimHeight"), &T.TitleSkimHeight },
				{ TEXT("TitleStartBack"), &T.TitleStartBack }, { TEXT("TitleStartSide"), &T.TitleStartSide },
				{ TEXT("TitleCouplerHz"), &T.TitleCouplerHz }, { TEXT("TitleCouplerDamping"), &T.TitleCouplerDamping }, { TEXT("TitleCouplerGain"), &T.TitleCouplerGain },
				{ TEXT("TitleCouplerStretch"), &T.TitleCouplerStretch }, { TEXT("TitleCouplerClose"), &T.TitleCouplerClose },
				{ TEXT("TitleApproachPassAt"), &T.TitleApproachPassAt }, { TEXT("TitleApproachSide"), &T.TitleApproachSide }, { TEXT("TitleApproachUp"), &T.TitleApproachUp },
				{ TEXT("TitleDroneBack"), &T.TitleDroneBack }, { TEXT("TitleDroneUp"), &T.TitleDroneUp }, { TEXT("TitleDiveCamSide"), &T.TitleDiveCamSide },
				{ TEXT("TitleDiveCamUp"), &T.TitleDiveCamUp }, { TEXT("TitleLoopCamSide"), &T.TitleLoopCamSide }, { TEXT("TitleFlybyUnder"), &T.TitleFlybyUnder },
				{ TEXT("TitleRunningVolume"), &T.TitleRunningVolume }, { TEXT("TitleHandheld"), &T.TitleHandheld },
				{ TEXT("TitleTumbleStopX"), &T.TitleTumbleStopX }, { TEXT("TitleTumbleCamSide"), &T.TitleTumbleCamSide }, { TEXT("TitleLeapLift"), &T.TitleLeapLift },
			};
			TArray<FString> Pairs;
			List.ParseIntoArray(Pairs, TEXT(";"));
			for (const FString& P : Pairs)
			{
				FString K, V;
				if (!P.Split(TEXT("="), &K, &V)) continue;
				if (float* const* F = Floats.Find(K)) **F = FCString::Atof(*V);
				else if (float* Graded = [&]() -> float*
					{
						// The kick's per-grade hit: KickHitstop0/1/2 (Normal/Good/Perfect), KickShake1, ...
						static const TCHAR* const Names[] = { TEXT("KickHitstop"), TEXT("KickShake"), TEXT("KickHitVolume"),
							TEXT("KickBoomVolume"), TEXT("KickBoomPitch"), TEXT("KickSubVolume"), TEXT("KickHitBlastScale"),
							TEXT("KickRumble"), TEXT("KickJolt") };
						float* const Arrays[] = { T.KickHitstop, T.KickShake, T.KickHitVolume, T.KickBoomVolume, T.KickBoomPitch, T.KickSubVolume,
							T.KickHitBlastScale, T.KickRumble, T.KickJolt };
						for (int32 N = 0; N < UE_ARRAY_COUNT(Names); N++)
							for (int32 G = 0; G < 3; G++)
								if (K == FString::Printf(TEXT("%s%d"), Names[N], G)) return &Arrays[N][G];
						return nullptr;
					}()) *Graded = FCString::Atof(*V);
				else if (K == TEXT("KickSubPitch")) T.KickSubPitch = FCString::Atof(*V);
				else if (float* Shaking = [&]() -> float*
					{
						const TMap<FString, float*> More = {
							{ TEXT("TraumaPerShake"), &T.TraumaPerShake }, { TEXT("TraumaDecay"), &T.TraumaDecay },
							{ TEXT("ShakeMaxTurn"), &T.ShakeMaxTurn }, { TEXT("ShakeMaxRoll"), &T.ShakeMaxRoll },
							{ TEXT("ShakeMaxOffset"), &T.ShakeMaxOffset }, { TEXT("ShakeFrequency"), &T.ShakeFrequency },
							{ TEXT("RumblePerShake"), &T.RumblePerShake }, { TEXT("KillVolume"), &T.KillVolume },
							{ TEXT("KillHitstop"), &T.KillHitstop }, { TEXT("KillHitstopEvery"), &T.KillHitstopEvery },
							{ TEXT("LastKillHitstop"), &T.LastKillHitstop }, { TEXT("KillChainWindow"), &T.KillChainWindow },
							{ TEXT("KillChainPitch"), &T.KillChainPitch }, { TEXT("KillPopLife"), &T.KillPopLife },
							{ TEXT("KillPopSize"), &T.KillPopSize }, { TEXT("KillPopRise"), &T.KillPopRise },
							{ TEXT("CollapseVolume"), &T.CollapseVolume }, { TEXT("CollapsePitch"), &T.CollapsePitch },
							{ TEXT("BreakVolume0"), &T.BreakVolume[0] }, { TEXT("BreakVolume1"), &T.BreakVolume[1] }, { TEXT("BreakVolume2"), &T.BreakVolume[2] },
							{ TEXT("BreakPitch0"), &T.BreakPitch[0] }, { TEXT("BreakPitch1"), &T.BreakPitch[1] }, { TEXT("BreakPitch2"), &T.BreakPitch[2] },
						};
						float* const* F = More.Find(K);
						return F ? *F : nullptr;
					}()) *Shaking = FCString::Atof(*V);
				else if (K == TEXT("KatanaTrailCount")) T.KatanaTrailCount = FCString::Atoi(*V);
				else if (K == TEXT("AttackColourSingle")) T.AttackColourSingle = FCString::Atoi(*V);

				else if (K == TEXT("HudLevelColours")) T.HudLevelColours = FCString::Atoi(*V);
				else if (K == TEXT("bAttackLevelColours")) T.bAttackLevelColours = FCString::ToBool(*V);
				else if (K == TEXT("KatanaTrailBlade")) T.KatanaTrailBlade = FCString::Atoi(*V);				else if (K == TEXT("bKatanaCrescent")) T.bKatanaCrescent = FCString::ToBool(*V);
				else if (K == TEXT("bKatanaCutCamera")) T.bKatanaCutCamera = FCString::ToBool(*V);
				else if (K == TEXT("KatanaTrailTint") || K == TEXT("KatanaHitTint"))
				{
					// r,g,b[,a]
					TArray<FString> C;
					V.ParseIntoArray(C, TEXT(","));
					FLinearColor& Tint = K == TEXT("KatanaTrailTint") ? T.KatanaTrailTint : T.KatanaHitTint;
					if (C.Num() >= 3) Tint = FLinearColor(FCString::Atof(*C[0]), FCString::Atof(*C[1]), FCString::Atof(*C[2]), C.Num() > 3 ? FCString::Atof(*C[3]) : 1.f);
				}
			}
		}
#endif
		return T;
	}();
	return Instance;
}

const FEFPMaterialSpec& FEFPMaterialSpec::Get(EBlockMaterial M)
{
	static const FEFPMaterialSpec Glass{ 15.f, 20.f, 40.f, 1, 0.35f, FLinearColor(0.70f, 0.88f, 1.00f, 0.35f) };
	static const FEFPMaterialSpec Wood{ 40.f, 40.f, 120.f, 1, 0.35f, FLinearColor(0.55f, 0.36f, 0.18f) };
	static const FEFPMaterialSpec Stone{ 90.f, 120.f, 400.f, 2, 0.35f, FLinearColor(0.50f, 0.50f, 0.52f) };
	switch (M)
	{
	case EBlockMaterial::Glass: return Glass;
	case EBlockMaterial::Stone: return Stone;
	default: return Wood;
	}
}
