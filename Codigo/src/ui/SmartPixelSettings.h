#pragma once
#include "filters/PixelFilters.h"
#include "SmartCameraFields.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <type_traits>

namespace compositor::ui {
inline bool stackablePixelFilter(filters::Kind kind){
    return int(kind)>=0&&int(kind)<=int(filters::Kind::ReduceNoise);
}

// Stable field names keep filter parameters independent of compiler layout.
inline void pixelFields(QJsonObject& json,filters::Settings& s,bool read){
    auto field=[&](const char* name,auto& value){
        using T=std::remove_reference_t<decltype(value)>;
        if(!read){
            if constexpr(std::is_enum_v<T>)json[name]=int(value);
            else json[name]=value;
        }else if(json.contains(name)){
            if constexpr(std::is_same_v<T,bool>)value=json[name].toBool();
            else if constexpr(std::is_same_v<T,double>)value=json[name].toDouble();
            else value=T(json[name].toInt());
        }
    };
    field("radius",s.radius);field("angle",s.angle);field("distance",s.distance);
    field("amount",s.amount);field("distortion",s.distortion);field("gaussian",s.gaussian);
    field("monochromatic",s.monochromatic);field("vignette",s.vignette);field("vignetteMidpoint",s.vignetteMidpoint);
    field("vignetteFeather",s.vignetteFeather);field("vignetteRound",s.vignetteRound);field("bloom",s.bloom);
    field("bloomThreshold",s.bloomThreshold);field("tonal",s.tonal);field("bloomAmount",s.bloomAmount);
    field("bloomRadius",s.bloomRadius);field("sharpenAmount",s.sharpenAmount);field("sharpenRadius",s.sharpenRadius);
    field("reduceNoiseStrength",s.reduceNoiseStrength);field("reduceNoiseDetail",s.reduceNoiseDetail);field("reduceNoiseColor",s.reduceNoiseColor);
    field("bloomGlow",s.bloomGlow);field("ditherLevels",s.ditherLevels);field("ditherStyle",s.ditherStyle);
    field("scanline",s.scanline);field("scanlineGlow",s.scanlineGlow);field("progressiveFrom",s.progressiveFrom);
    field("progressiveTo",s.progressiveTo);field("progressiveRadial",s.progressiveRadial);field("progressiveInverted",s.progressiveInverted);
    field("rgbSplitDistance",s.rgbSplitDistance);field("rgbSplitBlur",s.rgbSplitBlur);field("rgbSplitAngle",s.rgbSplitAngle);
    field("rgbSplitRadial",s.rgbSplitRadial);field("rgbSplitReach",s.rgbSplitReach);field("lens.effect",s.lens.effect);
    field("lens.threshold",s.lens.threshold);field("lens.flareAmount",s.lens.flareAmount);field("lens.flareLength",s.lens.flareLength);
    field("lens.flareBlue",s.lens.flareBlue);field("lens.starAmount",s.lens.starAmount);field("lens.starLength",s.lens.starLength);
    field("lens.starAngle",s.lens.starAngle);field("lens.starPoints",s.lens.starPoints);field("lens.mistStrength",s.lens.mistStrength);
    field("lens.mistSize",s.lens.mistSize);field("lens.prismAmount",s.lens.prismAmount);field("lens.prismCopies",s.lens.prismCopies);
    field("lens.prismOffset",s.lens.prismOffset);field("lens.prismAngle",s.lens.prismAngle);field("lens.prismBlur",s.lens.prismBlur);
    field("lens.prismBothWays",s.lens.prismBothWays);field("lens.bokehRadius",s.lens.bokehRadius);field("lens.bokehBrightness",s.lens.bokehBrightness);
    field("lens.bokehRing",s.lens.bokehRing);field("lens.bokehShape",s.lens.bokehShape);
    auto point=[&](const char* key,std::optional<Point>& value){
        if(!read){if(value)json[key]=QJsonArray{value->x,value->y};return;}
        auto array=json[key].toArray();
        if(array.size()==2)value=Point{array[0].toDouble(),array[1].toDouble()};
    };
    point("progressiveStart",s.progressiveStart);
    point("progressiveEnd",s.progressiveEnd);
    point("rgbSplitCenter",s.rgbSplitCenter);
    point("lightCenter",s.volumetric.center);
    auto& light=s.volumetric;
    field("intensity",light.intensity);field("length",light.length);field("haze",light.haze);
    field("size",light.size);field("shafts",light.shafts);field("lightDistance",light.distance);
    field("depthContrast",light.depthContrast);field("keepClear",light.keepsSubjectClear);
    field("lightR",light.color[0]);field("lightG",light.color[1]);field("lightB",light.color[2]);
    field("rimCount",s.rimLight.count);field("rimGlow",s.rimLight.glow);
    if(read){
        auto lights=json["rim"].toArray();
        if(lights.size()==3)for(int i=0;i<3;++i){
            auto a=lights[i].toArray();
            if(a.size()!=7)throw std::runtime_error("Luz de contorno inválida");
            s.rimLight.lights[i]={a[0].toDouble(),{a[1].toDouble(),a[2].toDouble(),a[3].toDouble()},
                a[4].toDouble(),a[5].toDouble(),a[6].toDouble()};
        }
    }else{
        QJsonArray lights;
        for(const auto& l:s.rimLight.lights)lights.append(QJsonArray{l.angle,l.color[0],l.color[1],l.color[2],l.strength,l.width,l.choke});
        json["rim"]=lights;
    }
}
inline std::string pixelSettings(const filters::Request& job){
    QJsonObject json{{"pixelFilter",int(job.kind)},{"seed",double(job.seed)}};
    auto settings=job.settings;
    pixelFields(json,settings,false);
    if(job.kind==filters::Kind::CameraRaw){
        QJsonObject raw;
        auto values=job.cameraRaw;
        cameraFields(raw,values,false);
        json["raw"]=raw;
    }
    return QJsonDocument(json).toJson(QJsonDocument::Compact).toStdString();
}
inline bool readPixelSettings(const SmartFilter& effect,filters::Request& job){
    auto json=QJsonDocument::fromJson(QByteArray::fromStdString(effect.settings)).object();
    if(!json.contains("pixelFilter"))return false;
    const int kind=json["pixelFilter"].toInt(-1);
    if(kind<0||kind>int(filters::Kind::ReduceNoise)||!stackablePixelFilter(filters::Kind(kind)))
        throw std::runtime_error("Filtro de píxeles incompatible");
    job.kind=filters::Kind(kind);
    job.seed=uint32_t(std::clamp(json["seed"].toDouble(),0.,4294967295.));
    pixelFields(json,job.settings,true);
    if(job.kind==filters::Kind::CameraRaw){
        auto raw=json["raw"].toObject();
        cameraFields(raw,job.cameraRaw,true);
        job.cameraRawView.scopeLimit=-1;
    }
    job.settings=job.settings.normalized();
    return true;
}
}
