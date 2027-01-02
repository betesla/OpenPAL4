# Apple launcher and player share one application bundle and one brand icon.
function(pal4_add_app_icon target)
    set(branding "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../../assets/branding")
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/app-icon")
    if(IOS)
        set(source "${branding}/openpal4-ios.png")
        set(catalog "${dir}/Icons.xcassets")
        set(iconset "${catalog}/AppIcon.appiconset")
        file(MAKE_DIRECTORY "${iconset}")
        file(CONFIGURE OUTPUT "${iconset}/Contents.json" CONTENT [=[
{
  "images": [{"filename":"OpenPAL4.png","idiom":"universal","platform":"ios","size":"1024x1024"}],
  "info": {"author":"xcode","version":1}
}
]=])
        set(icons "${dir}/Assets.car" "${dir}/AppIcon60x60@2x.png" "${dir}/AppIcon76x76@2x~ipad.png")
        add_custom_command(OUTPUT ${icons}
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${source}" "${iconset}/OpenPAL4.png"
            COMMAND /usr/bin/xcrun actool "${catalog}" --compile "${dir}"
                --platform iphoneos --target-device iphone --target-device ipad
                --minimum-deployment-target "${CMAKE_OSX_DEPLOYMENT_TARGET}" --app-icon AppIcon
                --output-partial-info-plist "${dir}/IconInfo.plist"
            DEPENDS "${source}" "${iconset}/Contents.json" VERBATIM)
    else()
        set(source "${branding}/openpal4.icns")
        set(icons "${dir}/OpenPAL4.icns")
        add_custom_command(OUTPUT "${icons}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${source}" "${icons}"
            DEPENDS "${source}" VERBATIM)
        set_target_properties(${target} PROPERTIES MACOSX_BUNDLE_ICON_FILE OpenPAL4.icns)
    endif()
    set_source_files_properties(${icons} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(${target} PRIVATE ${icons})
endfunction()
