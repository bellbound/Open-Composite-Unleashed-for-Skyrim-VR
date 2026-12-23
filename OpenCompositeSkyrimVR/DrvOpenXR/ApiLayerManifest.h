#pragma once

// Validation of one xrlayers/ manifest, shared by DrvOpenXR.cpp and tests/ApiLayerManifestSelfTest.cpp
// so the test exercises the code that ships.

#ifdef _WIN32

#include <json/json.h>
#include <windows.h>

#include <fstream>
#include <iterator>
#include <string>

namespace ocu_api_layers {

enum class ManifestStatus {
	Ok,
	CannotOpen,
	BadJson,
	BadFields,
	EmptyField,
	BareFilename,
	Unresolvable,
	OutsideRoot,
	MissingDll,
};

struct Manifest {
	std::string name; // api_layer.name
	std::string libraryPath; // api_layer.library_path as written
	std::string library; // the same, resolved to a canonical path
	std::string jsonErrors;
};

// Full path with "..\" and friends resolved. Empty if it can't be resolved.
inline std::string CanonicalPath(const std::string& path)
{
	char full[MAX_PATH]{};
	const DWORD len = GetFullPathNameA(path.c_str(), static_cast<DWORD>(std::size(full)), full, nullptr);
	if (len == 0 || len >= std::size(full))
		return {};
	return full;
}

inline std::string DirectoryOf(const std::string& path)
{
	const size_t slash = path.find_last_of("\\/");
	return slash == std::string::npos ? std::string{} : path.substr(0, slash);
}

// Both canonical, both without a trailing separator. The boundary check stops C:\Game matching
// C:\GameOther.
inline bool PathIsWithin(const std::string& root, const std::string& path)
{
	if (root.empty() || path.size() <= root.size())
		return false;
	if (_strnicmp(root.c_str(), path.c_str(), root.size()) != 0)
		return false;
	return path[root.size()] == '\\' || path[root.size()] == '/';
}

inline bool SameLayerName(const std::string& a, const std::string& b)
{
	return _stricmp(a.c_str(), b.c_str()) == 0;
}

// `out` holds whatever was read before the rejection, for the caller's log line.
inline ManifestStatus ReadManifest(const std::string& path, const std::string& gameRoot, Manifest& out)
{
	std::ifstream stream(path);
	if (!stream.is_open())
		return ManifestStatus::CannotOpen;

	Json::CharReaderBuilder builder;
	Json::Value root;
	if (!Json::parseFromStream(builder, stream, &root, &out.jsonErrors) || root.isNull())
		return ManifestStatus::BadJson;

	// jsoncpp throws when a non-object is indexed by name.
	if (!root.isObject())
		return ManifestStatus::BadFields;
	const Json::Value& layer = root["api_layer"];
	if (!layer.isObject() || !layer["name"].isString() || !layer["library_path"].isString())
		return ManifestStatus::BadFields;

	out.name = layer["name"].asString();
	out.libraryPath = layer["library_path"].asString();
	const std::string& lib = out.libraryPath;
	if (out.name.empty() || lib.empty())
		return ManifestStatus::EmptyField;

	// The loader hands a bare filename to the normal DLL search, which reaches outside the game folder.
	if (lib.find_first_of("\\/") == std::string::npos)
		return ManifestStatus::BareFilename;

	// Absolute as-is, otherwise relative to the manifest - the loader's own rule.
	const auto isSlash = [](char c) { return c == '\\' || c == '/'; };
	const bool absolute = lib.size() >= 2 && (lib[1] == ':' || (isSlash(lib[0]) && isSlash(lib[1])));
	out.library = CanonicalPath(absolute ? lib : DirectoryOf(path) + "\\" + lib);
	if (out.library.empty())
		return ManifestStatus::Unresolvable;

	// Keeps the layer in the mod manager's view. Not a security boundary: a junction defeats it.
	if (!PathIsWithin(gameRoot, out.library))
		return ManifestStatus::OutsideRoot;

	if (GetFileAttributesA(out.library.c_str()) == INVALID_FILE_ATTRIBUTES)
		return ManifestStatus::MissingDll;

	return ManifestStatus::Ok;
}

} // namespace ocu_api_layers

#endif
