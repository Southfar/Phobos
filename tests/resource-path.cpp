#include "../src/Utilities/ResourcePath.h"
#include "../src/Utilities/ExtendedINI.h"
#include <cassert>

int main()
{
	using namespace ResourcePath;
	Nomination n;
	assert(Resolve("Graphics/Tanks/Tank.VXL", "Graphics/Shared/Static.HvA", n));
	assert(n.ImageFormat == Format::VXL);
	assert(n.Image == "Graphics\\Tanks\\Tank.VXL");
	assert(n.HVA == "Graphics\\Shared\\Static.HvA");
	assert(Resolve("Graphics/Tanks/Tank.vxl", "", n));
	assert(n.HVA == "Graphics\\Tanks\\Tank.hva");
	assert(Resolve("Graphics/Tanks/Tank.vxl", "Static.hva", n));
	assert(n.HVA == "Static.hva");
	assert(Resolve("Bob.SHP", "invalid.vxl", n) && n.HVA.empty());
	assert(!Resolve("Bob", "", n));
	assert(!Resolve("Bob.hva", "", n));
	assert(!Resolve("Bob.vxl", "Bob.shp", n));
	assert(!IsQualified("Bob.vxl"));
	assert(IsQualified("Graphics/Bob.vxl"));
	assert(IsQualified("C:\\Graphics\\Bob.vxl"));
	assert(Classify("folder.vxl/Bob") == Format::Invalid);
	assert(ExtendedINI::CanonicalKey("image/resource") == "Image/Resource");
	assert(ExtendedINI::CanonicalKey("hva/resource") == "HVA/Resource");
	assert(ExtendedINI::CanonicalKey("icon/resource") == "Icon/Resource");
	assert(ExtendedINI::CanonicalKey("icon/text/font/resource") == "Icon/Text/Font/Resource");
	assert(ExtendedINI::CanonicalKey("ICON/TEXT/OFFSET") == "Icon/Text/Offset");
	assert(ExtendedINI::CanonicalKey("image/flat") == "Image/Flat");
	assert(ExtendedINI::CanonicalKey("drawflat") == "DrawFlat");
	assert(ExtendedINI::CanonicalKey("flat") == "Flat");
	int level = 0;
	bool explicitResource = false;
	assert(LevelINI::IconKey("VeterancyLevel2/Icon/Resource", level, &explicitResource)
		&& level == 2 && explicitResource);
	assert(LevelINI::IconKey("VeterancyLevel3/Icon", level, &explicitResource)
		&& level == 3 && !explicitResource);
	assert(!LevelINI::IconKey("VeterancyLevel2/Icon/Opacity", level));
	assert(!LevelINI::IconKey("VeterancyLevel1/Icon/Resource", level));
	assert(LevelINI::Canonical(1, "Icon/Resource") == "Icon/Resource");
	assert(LevelINI::Canonical(2, "Icon/Resource") == "VeterancyLevel2/Icon/Resource");
}
