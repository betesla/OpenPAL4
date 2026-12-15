#pragma once
#include <string>
#include <string_view>

// Source widget presentation semantics, not game rules. StaticImage inherits
// stored Window text but its renderer only draws images; MultiLineEditbox's
// public onTextChanged always preserves a final newline.
inline bool ChapterSourceControlDrawsText(std::string_view type){
    return type.ends_with("StaticText")||type.ends_with("Editbox")||type.ends_with("Button");
}
inline std::string ChapterSourceStoredText(std::string_view type,std::string text){
    if(type.ends_with("MultiLineEditbox")&&(text.empty()||text.back()!='\n'))text+='\n';
    return text;
}
