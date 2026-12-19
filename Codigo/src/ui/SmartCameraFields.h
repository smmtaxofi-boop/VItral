#pragma once
#include "filters/PixelFilters.h"
#include <QJsonObject>
#include <QJsonArray>
#include <type_traits>

namespace compositor::ui {
inline void cameraFields(QJsonObject& json,filters::CameraRawSettings& raw,bool read){
    auto field=[&](const char* key,auto& value){
        using T=std::remove_reference_t<decltype(value)>;
        if(read){
            if(!json.contains(key))return;
            if constexpr(std::is_enum_v<T>)value=T(json[key].toInt());
            else if constexpr(std::is_same_v<T,bool>)value=json[key].toBool();
            else value=json[key].toDouble();
        }else if constexpr(std::is_enum_v<T>)json[key]=int(value);
        else json[key]=value;
    };
    field("whiteBalance",raw.whiteBalance);
    field("temperature",raw.temperature);
    field("tint",raw.tint);
    field("exposure",raw.exposure);
    field("contrast",raw.contrast);
    field("highlights",raw.highlights);
    field("shadows",raw.shadows);
    field("whites",raw.whites);
    field("blacks",raw.blacks);
    field("vibrance",raw.vibrance);
    field("saturation",raw.saturation);
    field("texture",raw.texture);
    field("clarity",raw.clarity);
    field("dehaze",raw.dehaze);
    field("glow",raw.glow);
    field("glowRange",raw.glowRange);
    field("glowSpread",raw.glowSpread);
    field("glowWarmth",raw.glowWarmth);
    field("glowStyle",raw.glowStyle);
    field("vignetteAmount",raw.vignetteAmount);
    field("vignetteMidpoint",raw.vignetteMidpoint);
    field("vignetteRoundness",raw.vignetteRoundness);
    field("vignetteFeather",raw.vignetteFeather);
    field("vignetteHighlights",raw.vignetteHighlights);
    field("vignetteStyle",raw.vignetteStyle);
    field("grainAmount",raw.grainAmount);
    field("grainSize",raw.grainSize);
    field("grainRoughness",raw.grainRoughness);
    field("curve.shadows",raw.curve.shadows);
    field("curve.darks",raw.curve.darks);
    field("curve.lights",raw.curve.lights);
    field("curve.highlights",raw.curve.highlights);
    field("curve.shadowSplit",raw.curve.shadowSplit);
    field("curve.darkSplit",raw.curve.darkSplit);
    field("curve.lightSplit",raw.curve.lightSplit);
    field("curve.refineSaturation",raw.curve.refineSaturation);
    field("grading.blending",raw.grading.blending);
    field("grading.balance",raw.grading.balance);
    field("detail.sharpenAmount",raw.detail.sharpenAmount);
    field("detail.sharpenRadius",raw.detail.sharpenRadius);
    field("detail.sharpenDetail",raw.detail.sharpenDetail);
    field("detail.sharpenMasking",raw.detail.sharpenMasking);
    field("detail.noiseLuminance",raw.detail.noiseLuminance);
    field("detail.noiseLuminanceDetail",raw.detail.noiseLuminanceDetail);
    field("detail.noiseLuminanceContrast",raw.detail.noiseLuminanceContrast);
    field("detail.noiseColor",raw.detail.noiseColor);
    field("detail.noiseColorDetail",raw.detail.noiseColorDetail);
    field("detail.noiseColorSmoothness",raw.detail.noiseColorSmoothness);
    field("optics.removeChromaticAberration",raw.optics.removeChromaticAberration);
    field("optics.enableLensProfile",raw.optics.enableLensProfile);
    field("optics.profileDistortion",raw.optics.profileDistortion);
    field("optics.profileVignetting",raw.optics.profileVignetting);
    field("optics.distortion",raw.optics.distortion);
    field("optics.purpleAmount",raw.optics.purpleAmount);
    field("optics.purpleHueLow",raw.optics.purpleHueLow);
    field("optics.purpleHueHigh",raw.optics.purpleHueHigh);
    field("optics.greenAmount",raw.optics.greenAmount);
    field("optics.greenHueLow",raw.optics.greenHueLow);
    field("optics.greenHueHigh",raw.optics.greenHueHigh);
    field("optics.vignetteAmount",raw.optics.vignetteAmount);
    field("optics.vignetteMidpoint",raw.optics.vignetteMidpoint);
    field("geometry.upright",raw.geometry.upright);
    field("geometry.projection",raw.geometry.projection);
    field("geometry.vertical",raw.geometry.vertical);
    field("geometry.horizontal",raw.geometry.horizontal);
    field("geometry.rotate",raw.geometry.rotate);
    field("geometry.aspect",raw.geometry.aspect);
    field("geometry.scale",raw.geometry.scale);
    field("geometry.offsetX",raw.geometry.offsetX);
    field("geometry.offsetY",raw.geometry.offsetY);
    field("geometry.constrainCrop",raw.geometry.constrainCrop);
    field("calibration.process",raw.calibration.process);
    field("calibration.shadowTint",raw.calibration.shadowTint);
    field("calibration.redHue",raw.calibration.redHue);
    field("calibration.redSaturation",raw.calibration.redSaturation);
    field("calibration.greenHue",raw.calibration.greenHue);
    field("calibration.greenSaturation",raw.calibration.greenSaturation);
    field("calibration.blueHue",raw.calibration.blueHue);
    field("calibration.blueSaturation",raw.calibration.blueSaturation);
    auto curve=[&](const char* key,std::vector<Point>& points){
        QJsonArray values;
        if(read){
            if(!json.contains(key))return;
            points.clear();
            for(const auto& row:json[key].toArray()){
                auto pair=row.toArray();
                if(pair.size()!=2)throw std::runtime_error("Curva inválida");
                points.push_back({pair[0].toDouble(),pair[1].toDouble()});
            }
        }else{
            for(auto p:points)values.append(QJsonArray{p.x,p.y});
            json[key]=values;
        }
    };
    curve("rgb",raw.curve.rgb);curve("red",raw.curve.red);
    curve("green",raw.curve.green);curve("blue",raw.curve.blue);
    auto mixer=[&](const char* key,auto& channels){
        QJsonArray values;
        if(read){
            values=json[key].toArray();
            if(values.size()!=8)throw std::runtime_error("Mezclador inválido");
            for(int i=0;i<8;++i)channels[i]=values[i].toDouble();
        }else{
            for(auto v:channels)values.append(v);
            json[key]=values;
        }
    };
    mixer("mixHue",raw.mixer.hue);mixer("mixSat",raw.mixer.saturation);mixer("mixLum",raw.mixer.luminance);
    auto grade=[&](const char* key,filters::CameraRawGradeWheel& wheel){
        if(read){
            auto vals=json[key].toArray();
            if(vals.size()!=3)throw std::runtime_error("Gradación inválida");
            wheel={vals[0].toDouble(),vals[1].toDouble(),vals[2].toDouble()};
        }else json[key]=QJsonArray{wheel.hue,wheel.saturation,wheel.luminance};
    };
    grade("gradeShadows",raw.grading.shadows);grade("gradeMids",raw.grading.midtones);
    grade("gradeHighlights",raw.grading.highlights);grade("gradeGlobal",raw.grading.global);
    if(read){
        raw.geometry.guides.clear();raw.mixer.points.clear();
        for(auto entry:json["guides"].toArray()){
            auto v=entry.toArray();
            if(v.size()!=4)throw std::runtime_error("Guía inválida");
            raw.geometry.guides.push_back({v[0].toDouble(),v[1].toDouble(),v[2].toDouble(),v[3].toDouble()});
        }
        for(auto entry:json["points"].toArray()){
            auto v=entry.toArray();
            if(v.size()!=10)throw std::runtime_error("Muestra inválida");
            raw.mixer.points.push_back({v[0].toDouble(),v[1].toDouble(),v[2].toDouble(),
                v[3].toDouble(),v[4].toDouble(),v[5].toDouble(),v[6].toDouble(),v[7].toDouble(),v[8].toDouble(),v[9].toBool()});
        }
        if(!raw.isValid())throw std::runtime_error("Ajustes de Camera Raw inválidos");
    }else{
        QJsonArray guides,points;
        for(auto g:raw.geometry.guides)guides.append(QJsonArray{g.startX,g.startY,g.endX,g.endY});
        for(auto p:raw.mixer.points)points.append(QJsonArray{p.hue,p.saturation,p.luminance,p.hueShift,p.saturationShift,
            p.luminanceShift,p.hueRange,p.saturationRange,p.luminanceRange,p.visualize});
        json["guides"]=guides;json["points"]=points;
    }
}
}
