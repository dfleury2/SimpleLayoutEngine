import org.jetbrains.intellij.platform.gradle.TestFrameworkType

plugins {
    id("java")
    id("org.jetbrains.kotlin.jvm") version "2.1.20"
    id("org.jetbrains.intellij.platform") version "2.5.0"
    id("org.jetbrains.grammarkit") version "2022.3.2.2"
}

group = "fr.simplecpp"
version = "0.1.0"

repositories {
    mavenCentral()
    maven("https://cache-redirector.jetbrains.com/intellij-dependencies")
    intellijPlatform {
        defaultRepositories()
    }
}

dependencies {
    intellijPlatform {
        // The plugin only depends on com.intellij.modules.platform: it works in CLion.
        intellijIdeaCommunity(providers.gradleProperty("platformVersion"))
        testFramework(TestFrameworkType.Platform)
    }
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.opentest4j:opentest4j:1.3.0")
}

kotlin {
    jvmToolchain(21)
}

intellijPlatform {
    buildSearchableOptions = false
    pluginConfiguration {
        ideaVersion {
            sinceBuild = "251"
            untilBuild = provider { null }
        }
    }
}

val generatedDir = layout.buildDirectory.dir("generated/grammarkit")

sourceSets {
    main {
        java.srcDir(generatedDir)
    }
}

tasks {
    generateParser {
        sourceFile.set(file("src/main/grammar/Sle.bnf"))
        targetRootOutputDir.set(generatedDir)
        pathToParser.set("fr/simplecpp/sle/parser/SleParser.java")
        pathToPsiRoot.set("fr/simplecpp/sle/psi")
        purgeOldFiles.set(true)
    }
    compileKotlin { dependsOn(generateParser) }
    compileJava { dependsOn(generateParser) }

    // The tests read the .layout files of the repository (examples, illustrations of the specification)
    test {
        systemProperty("sle.repository", rootDir.parentFile.absolutePath)
    }
}
