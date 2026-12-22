"""Adds release signing (from android/key.properties) to the build.gradle.kts made by `flutter create`.
Used by the GitHub build when the signing secrets are set. Safe to run more than once."""
import re, sys

path = sys.argv[1]
s = open(path).read()
if 'keystoreProperties' in s:
    print('already patched'); sys.exit(0)

s = 'import java.io.FileInputStream\nimport java.util.Properties\n\n' + s
loader = '''val keystoreProperties = Properties()
val keystorePropertiesFile = rootProject.file("key.properties")
if (keystorePropertiesFile.exists()) {
    keystoreProperties.load(FileInputStream(keystorePropertiesFile))
}

android {'''
s = s.replace('android {', loader, 1)
signing = '''    signingConfigs {
        create("release") {
            keyAlias = keystoreProperties["keyAlias"] as String
            keyPassword = keystoreProperties["keyPassword"] as String
            storeFile = file(keystoreProperties["storeFile"] as String)
            storePassword = keystoreProperties["storePassword"] as String
        }
    }

    buildTypes {'''
assert '    buildTypes {' in s, 'buildTypes block not found'
s = s.replace('    buildTypes {', signing, 1)
s, n = re.subn(r'signingConfig\s*=\s*signingConfigs\.getByName\("debug"\)', 'signingConfig = signingConfigs.getByName("release")', s)
assert n >= 1, 'debug signing line not found'
open(path, 'w').write(s)
print('release signing added')
