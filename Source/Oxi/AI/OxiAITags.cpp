// ELP 2026

#include "AI/OxiAITags.h"

namespace OxiAITags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Close, "AI.Threat.Close", "The threat came inside the enemy's close range.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Exposed, "AI.Threat.Exposed", "The threat gained a clear line to the enemy.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Aimed, "AI.Threat.Aimed", "The threat held its aim on the enemy for the profile's aimed time.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_Hit, "AI.Threat.Hit", "The enemy took damage after none for the profile's just-hit time.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Threat_DashLanding, "AI.Threat.DashLanding", "The threat started a dash that ends near the enemy.");
}
