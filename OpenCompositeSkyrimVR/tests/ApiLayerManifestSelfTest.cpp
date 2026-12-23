// Self-test for xrlayers/ manifest discovery: runs the fixtures through the validation in
// DrvOpenXR/ApiLayerManifest.h, with the fixture folder standing in for the game folder.
//
//   Build:  cmake --build <dir> --target OCUApiLayerManifestSelfTest
//   Run:    <dir>/tests/OCUApiLayerManifestSelfTest.exe        exit 0 = pass

#include "DrvOpenXR/ApiLayerManifest.h"

#include <cstdio>
#include <string>

using namespace ocu_api_layers;

#ifndef OCU_FIXTURE_DIR
#define OCU_FIXTURE_DIR "xrlayers-fixtures"
#endif

static int failures = 0;

static const char* Tag(ManifestStatus status)
{
	switch (status) {
	case ManifestStatus::Ok: return "ok";
	case ManifestStatus::CannotOpen: return "cannot-open";
	case ManifestStatus::BadJson: return "bad-json";
	case ManifestStatus::BadFields: return "bad-fields";
	case ManifestStatus::EmptyField: return "empty-field";
	case ManifestStatus::BareFilename: return "bare-filename";
	case ManifestStatus::Unresolvable: return "unresolvable";
	case ManifestStatus::OutsideRoot: return "outside-root";
	case ManifestStatus::MissingDll: return "missing-dll";
	}
	return "?";
}

struct FixtureCase {
	const char* file;
	const char* expected;
};

// Every fixture, and the stage it must be rejected at. The two accepted ones name placeholder .dll
// files kept beside them; only their existence is checked.
static const FixtureCase kFixtures[] = {
	{ "01-valid-reference.json", "ok" },
	{ "02-malformed-json.json", "bad-json" },
	{ "03-missing-fields.json", "bad-fields" },
	{ "04-no-api-layer-node.json", "bad-fields" },
	{ "05-missing-dll.json", "missing-dll" },
	{ "06-escapes-game-root.json", "outside-root" },
	{ "07-absolute-outside.json", "outside-root" },
	{ "08-bare-filename.json", "bare-filename" },
	{ "09-empty-name.json", "empty-field" },
	{ "10-wrong-types.json", "bad-fields" },
	{ "11-empty-file.json", "bad-json" },
	{ "12-unknown-extra-key.json", "ok" },
	{ "13-root-not-object.json", "bad-fields" },
};

static void ManifestTests()
{
	const std::string gameRoot = CanonicalPath(OCU_FIXTURE_DIR);

	printf("Manifest validation (%s)\n", OCU_FIXTURE_DIR);
	for (const FixtureCase& c : kFixtures) {
		const std::string full = std::string(OCU_FIXTURE_DIR) + "\\" + c.file;
		Manifest manifest;
		const std::string got = Tag(ReadManifest(full, gameRoot, manifest));
		const bool ok = got == c.expected;
		printf("  %-30s %-14s %s\n", c.file, got.c_str(), ok ? "ok" : "*** FAIL ***");
		if (!ok) {
			printf("      expected %s\n", c.expected);
			failures++;
		}
	}
}

// ── Duplicate names ───────────────────────────────────────────────────────────────────────────

// The loader does not deduplicate, so DiscoverApiLayers drops a second manifest with the same name.
static void DuplicateNameTests()
{
	printf("\nDuplicate layer names\n");

	const std::string accepted = "XR_APILAYER_FIXTURE_valid";
	struct Case {
		const char* candidate;
		bool duplicate;
	};
	static const Case cases[] = {
		{ "XR_APILAYER_FIXTURE_valid", true },
		{ "xr_apilayer_fixture_valid", true },
		{ "XR_APILAYER_FIXTURE_VALID", true },
		{ "XR_APILAYER_FIXTURE_valid2", false },
		{ "XR_APILAYER_FIXTURE_other", false },
	};

	for (const Case& c : cases) {
		const bool got = SameLayerName(accepted, c.candidate);
		printf("  %-32s %-10s %s\n", c.candidate, got ? "DUPLICATE" : "new",
		    got == c.duplicate ? "ok" : "*** FAIL ***");
		if (got != c.duplicate)
			failures++;
	}
}

// ── Containment ───────────────────────────────────────────────────────────────────────────────

static void Expect(const char* what, const std::string& root, const std::string& raw, bool want)
{
	const bool got = PathIsWithin(root, CanonicalPath(raw));
	printf("  %-52s %-8s %s\n", what, got ? "INSIDE" : "OUTSIDE", got == want ? "ok" : "*** FAIL ***");
	if (got != want)
		failures++;
}

static void ContainmentTests()
{
	const std::string root = "C:\\Game\\SkyrimVR";
	printf("\nContainment (game folder %s)\n", root.c_str());

	Expect("xrlayers\\.\\layer.dll", root, root + "\\xrlayers\\.\\layer.dll", true);
	Expect("xrlayers\\..\\Data\\SKSE\\Plugins\\mod.dll (SKSE hybrid)", root,
	    root + "\\xrlayers\\..\\Data\\SKSE\\Plugins\\mod.dll", true);
	Expect("deep subdirectory", root, root + "\\a\\b\\c\\d.dll", true);
	Expect("lowercase drive, mixed case elsewhere", root, "c:\\game\\skyrimvr\\xrlayers\\x.dll", true);
	Expect("forward slashes", root, root + "/xrlayers/x.dll", true);

	Expect("..\\..\\..\\Windows\\System32\\version.dll", root,
	    root + "\\xrlayers\\..\\..\\..\\Windows\\System32\\version.dll", false);
	Expect("absolute C:\\Windows\\System32\\version.dll", root, "C:\\Windows\\System32\\version.dll", false);
	Expect("sibling sharing a prefix, C:\\Game\\SkyrimVROther\\x.dll", root,
	    "C:\\Game\\SkyrimVROther\\x.dll", false);
	Expect("the root itself, not a child of it", root, root, false);
	Expect("the root's parent", root, "C:\\Game\\x.dll", false);
}

int main()
{
	ManifestTests();
	DuplicateNameTests();
	ContainmentTests();
	printf("\n%s\n", failures == 0 ? "PASS - all cases as expected" : "FAIL");
	return failures == 0 ? 0 : 1;
}
