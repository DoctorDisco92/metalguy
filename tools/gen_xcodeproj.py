#!/usr/bin/env python3
"""Writes ios/MetalGuy.xcodeproj/project.pbxproj (one iPad app target) so the repo needs no project generator.
Run again after adding or renaming a source file. Usage: gen_xcodeproj.py"""
import hashlib, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IOS = os.path.join(ROOT, 'ios')


def uid(s): return hashlib.md5(s.encode()).hexdigest()[:24].upper()


# (path relative to ios/, kind)
SOURCES = ['MetalGuy/App/Layout.swift', 'MetalGuy/App/Rig.swift', 'MetalGuy/App/SkinView.swift', 'MetalGuy/App/AudioController.swift',
           'MetalGuy/App/ContentView.swift', 'MetalGuy/App/MetalGuyApp.swift', 'MetalGuy/Engine/mg_engine.cpp', 'MetalGuy/Audio/MGAudioUnit.mm']
HEADERS = ['MetalGuy/Engine/mg_engine.h', 'MetalGuy/Audio/MGAudioUnit.h', 'MetalGuy/MetalGuy-Bridging-Header.h']
RESOURCES = [('MetalGuy/Resources/layout.json', 'text.json'), ('MetalGuy/Resources/skin', 'folder')]
PLIST = 'MetalGuy/Info.plist'
KIND = {'.swift': 'sourcecode.swift', '.cpp': 'sourcecode.cpp.cpp', '.mm': 'sourcecode.cpp.objcpp', '.h': 'sourcecode.c.h', '.plist': 'text.plist.xml'}


def q(s): return '"%s"' % s


def main():
    o = []
    fr = {}                                  # path -> file reference id
    def ref(path, kind=None):
        i = uid('ref' + path); fr[path] = i
        k = kind or KIND[os.path.splitext(path)[1]]
        o.append(f'\t\t{i} /* {os.path.basename(path)} */ = {{isa = PBXFileReference; lastKnownFileType = {k}; name = {os.path.basename(path)}; path = {q(path)}; sourceTree = SOURCE_ROOT; }};')
        return i
    prod = uid('product')
    o.append(f'\t\t{prod} /* MetalGuy.app */ = {{isa = PBXFileReference; explicitFileType = wrapper.application; includeInIndex = 0; path = MetalGuy.app; sourceTree = BUILT_PRODUCTS_DIR; }};')
    for p in SOURCES + HEADERS + [PLIST]: ref(p)
    for p, k in RESOURCES: ref(p, k)
    bf = []
    def build(path, tag):
        i = uid('bf' + tag + path); o.append(f'\t\t{i} /* {os.path.basename(path)} in {tag} */ = {{isa = PBXBuildFile; fileRef = {fr[path]}; }};'); return i
    src_b = [build(p, 'Sources') for p in SOURCES]
    res_b = [build(p, 'Resources') for p, _ in RESOURCES]
    files = [fr[p] for p in SOURCES + HEADERS + [PLIST]] + [fr[p] for p, _ in RESOURCES]
    g_main, g_prod, g_root = uid('gmain'), uid('gprod'), uid('groot')
    members = ', '.join(files)
    groups = (f'\t\t{g_root} = {{isa = PBXGroup; children = ({g_main}, {g_prod}, ); sourceTree = "<group>"; }};\n'
              f'\t\t{g_main} /* MetalGuy */ = {{isa = PBXGroup; children = ({members}, ); name = MetalGuy; sourceTree = "<group>"; }};\n'
              f'\t\t{g_prod} /* Products */ = {{isa = PBXGroup; children = ({prod}, ); name = Products; sourceTree = "<group>"; }};')
    sp, rp, fp = uid('srcphase'), uid('resphase'), uid('frameworks')
    tgt, proj = uid('target'), uid('project')
    cl_t, cl_p = uid('cfglist target'), uid('cfglist project')
    cfg = {n: (uid('tcfg' + n), uid('pcfg' + n)) for n in ('Debug', 'Release')}
    tset = {
        'ASSETCATALOG_COMPILER_GENERATE_SWIFT_ASSET_SYMBOL_EXTENSIONS': 'NO',
        'CLANG_CXX_LANGUAGE_STANDARD': q('c++17'), 'CLANG_ENABLE_MODULES': 'YES', 'CLANG_ENABLE_OBJC_ARC': 'YES',
        'CODE_SIGN_STYLE': 'Automatic', 'CURRENT_PROJECT_VERSION': '1', 'DEVELOPMENT_TEAM': '""',
        'GCC_OPTIMIZATION_LEVEL': '3', 'GENERATE_INFOPLIST_FILE': 'NO',
        'HEADER_SEARCH_PATHS': q('$(SRCROOT)/MetalGuy/Engine $(SRCROOT)/MetalGuy/Audio'),
        'INFOPLIST_FILE': q(PLIST), 'IPHONEOS_DEPLOYMENT_TARGET': '16.0',
        'LD_RUNPATH_SEARCH_PATHS': q('$(inherited) @executable_path/Frameworks'), 'MARKETING_VERSION': '2.2.0',
        'OTHER_CPLUSPLUSFLAGS': q('$(inherited) -ffp-contract=fast -fno-math-errno'),
        'PRODUCT_BUNDLE_IDENTIFIER': 'com.doctordisco.metalguy', 'PRODUCT_NAME': q('$(TARGET_NAME)'), 'SDKROOT': 'iphoneos',
        'SUPPORTED_PLATFORMS': q('iphoneos iphonesimulator'),
        'SWIFT_OBJC_BRIDGING_HEADER': q('MetalGuy/MetalGuy-Bridging-Header.h'), 'SWIFT_VERSION': '5.0', 'TARGETED_DEVICE_FAMILY': '2',
    }
    pset = {'ALWAYS_SEARCH_USER_PATHS': 'NO', 'CLANG_ENABLE_OBJC_ARC': 'YES', 'IPHONEOS_DEPLOYMENT_TARGET': '16.0', 'SDKROOT': 'iphoneos'}
    def conf(i, name, d, extra):
        s = ''.join(f'\t\t\t\t{k} = {v};\n' for k, v in sorted({**d, **extra}.items()))
        return f'\t\t{i} /* {name} */ = {{\n\t\t\tisa = XCBuildConfiguration;\n\t\t\tbuildSettings = {{\n{s}\t\t\t}};\n\t\t\tname = {name};\n\t\t}};'
    cfgs = []
    for n in ('Debug', 'Release'):
        dbg = n == 'Debug'
        cfgs.append(conf(cfg[n][0], n, tset, {'SWIFT_OPTIMIZATION_LEVEL': '"-Onone"' if dbg else '"-O"', 'SWIFT_ACTIVE_COMPILATION_CONDITIONS': 'DEBUG' if dbg else '""'}))
        cfgs.append(conf(cfg[n][1], n, pset, {'ONLY_ACTIVE_ARCH': 'YES' if dbg else 'NO'}))
    out = f'''// !$*UTF8*$!
{{
	archiveVersion = 1;
	classes = {{
	}};
	objectVersion = 56;
	objects = {{

{chr(10).join(x for x in o if 'PBXBuildFile' in x)}

{chr(10).join(x for x in o if 'PBXFileReference' in x)}

		{fp} /* Frameworks */ = {{isa = PBXFrameworksBuildPhase; buildActionMask = 2147483647; files = (); runOnlyForDeploymentPostprocessing = 0; }};
{groups}
		{tgt} /* MetalGuy */ = {{
			isa = PBXNativeTarget;
			buildConfigurationList = {cl_t};
			buildPhases = ({sp}, {fp}, {rp}, );
			buildRules = ();
			dependencies = ();
			name = MetalGuy;
			productName = MetalGuy;
			productReference = {prod};
			productType = "com.apple.product-type.application";
		}};
		{proj} /* Project object */ = {{
			isa = PBXProject;
			attributes = {{ BuildIndependentTargetsInParallel = 1; LastSwiftUpdateCheck = 1500; LastUpgradeCheck = 1500; }};
			buildConfigurationList = {cl_p};
			compatibilityVersion = "Xcode 14.0";
			developmentRegion = en;
			hasScannedForEncodings = 0;
			knownRegions = (en, Base, );
			mainGroup = {g_root};
			productRefGroup = {g_prod};
			projectDirPath = "";
			projectRoot = "";
			targets = ({tgt}, );
		}};
		{rp} /* Resources */ = {{isa = PBXResourcesBuildPhase; buildActionMask = 2147483647; files = ({', '.join(res_b)}, ); runOnlyForDeploymentPostprocessing = 0; }};
		{sp} /* Sources */ = {{isa = PBXSourcesBuildPhase; buildActionMask = 2147483647; files = ({', '.join(src_b)}, ); runOnlyForDeploymentPostprocessing = 0; }};
{chr(10).join(cfgs)}
		{cl_t} = {{isa = XCConfigurationList; buildConfigurations = ({cfg['Debug'][0]}, {cfg['Release'][0]}, ); defaultConfigurationIsVisible = 0; defaultConfigurationName = Release; }};
		{cl_p} = {{isa = XCConfigurationList; buildConfigurations = ({cfg['Debug'][1]}, {cfg['Release'][1]}, ); defaultConfigurationIsVisible = 0; defaultConfigurationName = Release; }};
	}};
	rootObject = {proj};
}}
'''
    d = os.path.join(IOS, 'MetalGuy.xcodeproj'); os.makedirs(d, exist_ok=True)
    open(os.path.join(d, 'project.pbxproj'), 'w').write(out)
    print('wrote', os.path.join(d, 'project.pbxproj'))


if __name__ == '__main__':
    main()
