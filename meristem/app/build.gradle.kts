plugins {
    alias(libs.plugins.kotlin.jvm)
    application
}

repositories {
    mavenCentral()
}

dependencies {
    implementation(project(":lib"))
    implementation(kotlin("scripting-jsr223"))
}

java {
    toolchain {
        languageVersion = JavaLanguageVersion.of(21)
    }
}

application {
    mainClass = "org.pacjo.hedge.meristem.GenerateKt"
}

// so that device scripts and the areole sources can be given as "devices/x.kts" / "../areole/..."
tasks.withType<JavaExec> {
    workingDir = rootDir
}
