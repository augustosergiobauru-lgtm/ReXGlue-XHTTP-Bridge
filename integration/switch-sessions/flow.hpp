#pragma once
#include <charconv>
#include <string_view>
#include <iostream>

// Only accepts the fixed HTTP/1.0 format of our local Python lab.
static bool complete_response(const std::string& data, int expected, std::string& body) {
    require(data.size() <= 4096, "response too large");
    auto end=data.find("\r\n\r\n");
    if(end==std::string::npos) return false;
    require(data.starts_with("HTTP/1.0 "+std::to_string(expected)+" "), "unexpected HTTP status");
    std::string_view headers(data.data(),end);
    constexpr std::string_view tag="\r\nContent-Length: ";
    auto pos=headers.find(tag);
    require(pos!=headers.npos && headers.find(tag,pos+1)==headers.npos &&
            headers.find("Transfer-Encoding:")==headers.npos,"unexpected framing");
    headers.remove_prefix(pos+tag.size());
    auto field=headers.substr(0,headers.find("\r\n"));
    size_t length=0;
    auto parsed=std::from_chars(field.data(),field.data()+field.size(),length);
    require(parsed.ec==std::errc{} && parsed.ptr==field.data()+field.size() && length<=128,"bad size");
    size_t received=data.size()-end-4;
    require(received<=length,"unexpected excess data");
    if(received<length) return false;
    body=data.substr(end+4);
    return true;
}

template<class Exchange> void session_flow(std::istream& input,Exchange exchange) {
    std::string token;
    require(bool(std::getline(input,token)) && token.size()==43 &&
        token.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==token.npos,
        "expected temporary lab token in lab.txt");
    auto call=[&](std::string method, std::string path, int code) {
        return exchange(method+" "+path+" HTTP/1.0\r\nHost: sessions.test\r\nAuthorization: Bearer "+
            token+"\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",code);
    };
    std::string id=call("POST","/v1/sessions",201);
    require(id.size()==32 && id.find_first_not_of("0123456789abcdef")==id.npos,"invalid session id");
    pass("session created");
    auto path="/v1/sessions/"+id;
    require(call("GET",path,200)=="active","unexpected session state");
    pass("session active");
    require(call("DELETE",path,204).empty(),"unexpected delete body");
    pass("session closed");
    require(call("GET",path,404)=="not found","session not removed");
    pass("closure confirmed");
}
