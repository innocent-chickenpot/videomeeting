#pragma once

#include<memory.h>

#define _DEF_BUFFER         (4096)
#define _DEF_CONTENT_SIZE	(1024)
#define _MAX_SIZE           (40)
#define _MAX_PATH           (260)

//自定义协议   先写协议头 再写协议结构
//登录 注册 获取好友信息 添加好友 聊天 发文件 下线请求
#define _DEF_PACK_BASE	(10000)
#define _DEF_PACK_COUNT (100)

#define _DEF_PROTOCOL_BASE  (10000)
#define _DEF_PROTOCOL_COUNT (100)

//注册
#define _DEF_PACK_REGISTER_RQ	(_DEF_PACK_BASE + 0 )
#define _DEF_PACK_REGISTER_RS	(_DEF_PACK_BASE + 1 )
//登录
#define _DEF_PACK_LOGIN_RQ	(_DEF_PACK_BASE + 2 )
#define _DEF_PACK_LOGIN_RS	(_DEF_PACK_BASE + 3 )


//返回的结果
//注册请求的结果
#define user_is_exist		(0)
#define register_success	(1)
//登录请求的结果
#define user_not_exist		(0)
#define password_error		(1)
#define login_success		(2)

// ------------------ 房间相关协议 ------------------
#define _DEF_PACK_CREATE_ROOM_RQ	(_DEF_PACK_BASE + 4)  // 10004
#define _DEF_PACK_CREATE_ROOM_RS	(_DEF_PACK_BASE + 5)  // 10005
#define _DEF_PACK_JOIN_ROOM_RQ		(_DEF_PACK_BASE + 6)  // 10006
#define _DEF_PACK_JOIN_ROOM_RS		(_DEF_PACK_BASE + 7)  // 10007
#define _DEF_PACK_LEAVE_ROOM_RQ		(_DEF_PACK_BASE + 8)  // 10008
#define _DEF_PACK_LEAVE_ROOM_RS		(_DEF_PACK_BASE + 9)  // 10009

// 创建房间结果
#define create_room_success		(1)
#define create_room_fail		(0)

// 加入房间结果
#define room_not_exist			(0)
#define room_password_error		(1)
#define join_room_success		(2)

// 离开房间结果
#define leave_room_success		(1)

// ------------------ 音频相关协议 ------------------
#define _DEF_PACK_AUDIO_REGISTER_RQ	(_DEF_PACK_BASE + 10)	// 10010
#define _DEF_PACK_AUDIO_REGISTER_RS	(_DEF_PACK_BASE + 11)	// 10011
#define _DEF_PACK_AUDIO_UNREGISTER_RQ	(_DEF_PACK_BASE + 12)	// 10012
#define _DEF_PACK_AUDIO_UNREGISTER_RS	(_DEF_PACK_BASE + 13)	// 10013
#define _DEF_PACK_ROOM_MEMBERS_SYNC	(_DEF_PACK_BASE + 14)	// 10014

#define audio_register_success		(1)
#define audio_register_fail		(0)

#define _MAX_ROOM_MEMBERS		(50)


typedef int PackType;

//协议结构
//注册
typedef struct STRU_REGISTER_RQ
{
	STRU_REGISTER_RQ():type(_DEF_PACK_REGISTER_RQ)
	{
		memset( tel  , 0, sizeof(tel));
		memset( name  , 0, sizeof(name));
		memset( password , 0, sizeof(password) );
	}
	//需要手机号码 , 密码, 昵称
	PackType type;
	char tel[_MAX_SIZE];
	char name[_MAX_SIZE];
	char password[_MAX_SIZE];

}STRU_REGISTER_RQ;

typedef struct STRU_REGISTER_RS
{
	//回复结果
	STRU_REGISTER_RS(): type(_DEF_PACK_REGISTER_RS) , result(register_success)
	{
	}
	PackType type;
	int result;

}STRU_REGISTER_RS;

//登录
typedef struct STRU_LOGIN_RQ
{
	//登录需要: 手机号 密码 
	STRU_LOGIN_RQ():type(_DEF_PACK_LOGIN_RQ)
	{
		memset( tel , 0, sizeof(tel) );
		memset( password , 0, sizeof(password) );
	}
	PackType type;
	char tel[_MAX_SIZE];
	char password[_MAX_SIZE];

}STRU_LOGIN_RQ;

typedef struct STRU_LOGIN_RS
{
	// 需要 结果 , 用户的id , 昵称
	STRU_LOGIN_RS(): type(_DEF_PACK_LOGIN_RS) , result(login_success),userid(0)
	{
		memset(name, 0, sizeof(name));
	}
	PackType type;
	int result;
	int userid;
	char name[_MAX_SIZE];   // 用户昵称

}STRU_LOGIN_RS;

// 创建房间请求
typedef struct STRU_CREATE_ROOM_RQ
{
	STRU_CREATE_ROOM_RQ():type(_DEF_PACK_CREATE_ROOM_RQ), userid(0)
	{
		memset(roomName, 0, sizeof(roomName));
		memset(password, 0, sizeof(password));
	}
	PackType type;
	int userid;
	char roomName[_MAX_SIZE];
	char password[_MAX_SIZE];
}STRU_CREATE_ROOM_RQ;

// 创建房间响应
typedef struct STRU_CREATE_ROOM_RS
{
	STRU_CREATE_ROOM_RS(): type(_DEF_PACK_CREATE_ROOM_RS), result(create_room_success), roomId(0)
	{
	}
	PackType type;
	int result;
	int roomId;
}STRU_CREATE_ROOM_RS;

// 加入房间请求
typedef struct STRU_JOIN_ROOM_RQ
{
	STRU_JOIN_ROOM_RQ():type(_DEF_PACK_JOIN_ROOM_RQ), userid(0), roomId(0)
	{
		memset(password, 0, sizeof(password));
		memset(userName, 0, sizeof(userName));
	}
	PackType type;
	int userid;
	int roomId;
	char password[_MAX_SIZE];
	char userName[_MAX_SIZE];
}STRU_JOIN_ROOM_RQ;

// 加入房间响应
typedef struct STRU_JOIN_ROOM_RS
{
	STRU_JOIN_ROOM_RS(): type(_DEF_PACK_JOIN_ROOM_RS), result(join_room_success), roomId(0)
	{
		memset(roomName, 0, sizeof(roomName));
	}
	PackType type;
	int result;
	int roomId;
	char roomName[_MAX_SIZE];
}STRU_JOIN_ROOM_RS;

// 离开房间请求
typedef struct STRU_LEAVE_ROOM_RQ
{
	STRU_LEAVE_ROOM_RQ():type(_DEF_PACK_LEAVE_ROOM_RQ), userid(0), roomId(0)
	{
	}
	PackType type;
	int userid;
	int roomId;
}STRU_LEAVE_ROOM_RQ;

// 离开房间响应
typedef struct STRU_LEAVE_ROOM_RS
{
	STRU_LEAVE_ROOM_RS(): type(_DEF_PACK_LEAVE_ROOM_RS), result(leave_room_success)
	{
	}
	PackType type;
	int result;
}STRU_LEAVE_ROOM_RS;

typedef struct STRU_AUDIO_REGISTER_RQ
{
	STRU_AUDIO_REGISTER_RQ(): type(_DEF_PACK_AUDIO_REGISTER_RQ),
		userid(0), roomId(0), ssrc(0), udp_port(0) {}
	PackType type;
	int userid;
	int roomId;
	uint32_t ssrc;
	uint16_t udp_port;
}STRU_AUDIO_REGISTER_RQ;

typedef struct STRU_AUDIO_REGISTER_RS
{
	STRU_AUDIO_REGISTER_RS(): type(_DEF_PACK_AUDIO_REGISTER_RS),
		result(audio_register_success), sfu_port(0) {}
	PackType type;
	int result;
	uint16_t sfu_port;
}STRU_AUDIO_REGISTER_RS;

typedef struct STRU_AUDIO_UNREGISTER_RQ
{
	STRU_AUDIO_UNREGISTER_RQ(): type(_DEF_PACK_AUDIO_UNREGISTER_RQ),
		userid(0), roomId(0) {}
	PackType type;
	int userid;
	int roomId;
}STRU_AUDIO_UNREGISTER_RQ;

typedef struct STRU_AUDIO_UNREGISTER_RS
{
	STRU_AUDIO_UNREGISTER_RS(): type(_DEF_PACK_AUDIO_UNREGISTER_RS),
		result(0) {}
	PackType type;
	int result;
}STRU_AUDIO_UNREGISTER_RS;

typedef struct STRU_ROOM_MEMBERS_SYNC
{
	STRU_ROOM_MEMBERS_SYNC(): type(_DEF_PACK_ROOM_MEMBERS_SYNC),
		roomId(0), count(0) { memset(members, 0, sizeof(members)); }
	PackType type;
	int roomId;
	int count;
	struct {
		int userid;
		char userName[_MAX_SIZE];
		uint32_t ssrc;
	} members[_MAX_ROOM_MEMBERS];
}STRU_ROOM_MEMBERS_SYNC;


