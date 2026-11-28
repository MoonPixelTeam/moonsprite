#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef GetObject
#undef GetObject
#endif
#include "quickjs.h"
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.Streams.h>
#include <string>
#include <vector>
namespace moon::extension {
// Data-only codecs used by native extension resources. No browser globals.
inline JSValue encodingBytes(JSContext* ctx,const std::uint8_t* bytes,std::size_t length){return JS_NewUint8ArrayCopy(ctx,bytes,length);}
struct EncodingInput {
 JSContext* context;JSValue buffer=JS_UNDEFINED;std::uint8_t* data=nullptr;std::size_t length=0;bool valid=false;
 EncodingInput(JSContext* ctx,JSValueConst value):context(ctx){std::size_t offset=0,unit=0;buffer=JS_GetTypedArrayBuffer(ctx,value,&offset,&length,&unit);if(JS_IsException(buffer))return;std::size_t capacity=0;data=JS_GetArrayBuffer(ctx,&capacity,buffer);if(unit!=1||offset>capacity||length>capacity-offset){data=nullptr;JS_ThrowTypeError(ctx,"Expected a byte array");return;}if(data)data+=offset;valid=true;}
 ~EncodingInput(){JS_FreeValue(context,buffer);}
};
inline JSValue encodingCall(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv,int operation){
 if(argc!=1)return JS_ThrowTypeError(ctx,"Encoding expects one argument");
 using namespace winrt::Windows::Security::Cryptography;
 try{
  if(operation==0||operation==3){std::size_t length=0;const char* value=JS_ToCStringLen(ctx,&length,argv[0]);if(!value)return JS_EXCEPTION;std::string text(value,length);JS_FreeCString(ctx,value);if(length>24u*1024u*1024u)return JS_ThrowRangeError(ctx,"Encoded text exceeds native input budget");
   if(operation==0){
    // QuickJS retains isolated UTF16 surrogates as WTF8; TextEncoder replaces
    // each such code unit with U+FFFD, preserving its three-byte length.
    for(std::size_t i=0;i+2<text.size();++i)if(std::uint8_t(text[i])==0xed&&std::uint8_t(text[i+1])>=0xa0&&std::uint8_t(text[i+1])<=0xbf&&(std::uint8_t(text[i+2])&0xc0)==0x80){text[i]=char(0xef);text[i+1]=char(0xbf);text[i+2]=char(0xbd);i+=2;}
    return encodingBytes(ctx,reinterpret_cast<const std::uint8_t*>(text.data()),text.size());
   }
   auto buffer=CryptographicBuffer::DecodeFromBase64String(winrt::to_hstring(text));winrt::com_array<std::uint8_t> bytes;CryptographicBuffer::CopyToByteArray(buffer,bytes);return encodingBytes(ctx,bytes.data(),bytes.size());
  }
  EncodingInput input(ctx,argv[0]);if(!input.valid)return JS_EXCEPTION;if(input.length>16u*1024u*1024u)return JS_ThrowRangeError(ctx,"Byte input exceeds native input budget");
  if(operation==1){if(input.length&&!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(input.data),int(input.length),nullptr,0))return JS_ThrowTypeError(ctx,"Invalid UTF-8 bytes");std::size_t offset=input.length>=3&&input.data[0]==0xef&&input.data[1]==0xbb&&input.data[2]==0xbf?3:0;return JS_NewStringLen(ctx,input.data?reinterpret_cast<const char*>(input.data+offset):"",input.length-offset);}
  auto buffer=CryptographicBuffer::CreateFromByteArray(winrt::array_view<const std::uint8_t>(input.data,std::uint32_t(input.length)));auto result=winrt::to_string(CryptographicBuffer::EncodeToBase64String(buffer));return JS_NewStringLen(ctx,result.data(),result.size());
 }catch(const winrt::hresult_error& error){return JS_ThrowTypeError(ctx,"%s",winrt::to_string(error.message()).c_str());}catch(const std::exception& error){return JS_ThrowTypeError(ctx,"%s",error.what());}
}
inline void installEncoding(JSContext* ctx,JSValueConst global){auto api=JS_NewObject(ctx);const char* names[]={"encodeUtf8","decodeUtf8","toBase64","fromBase64"};for(int i=0;i<4;++i)JS_SetPropertyStr(ctx,api,names[i],JS_NewCFunctionMagic(ctx,encodingCall,names[i],1,JS_CFUNC_generic_magic,i));JS_SetPropertyStr(ctx,global,"__moonEncoding",api);}
}
