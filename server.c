#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define MAX_BOOKINGS 500
#define MAX_TABLES 10
#define BUF 65536

typedef struct { int id; char name[40], location[40], cuisine[32], description[180], price[16], image[220], opening[8], closing[8]; float rating; } Restaurant;
typedef struct { int id, restaurant_id, seats; char name[20]; } Table;
typedef struct { int id, restaurant_id, table_id, guests; char customer[60], phone[24], date[16], start[8], end[8], status[16]; } Booking;

Restaurant restaurants[] = {
 {1,"Spicy Hub","Guntur","Andhra & Indian","Bold Andhra flavours, family-friendly dining and signature biryanis.","₹₹","https://images.unsplash.com/photo-1517248135467-4c7edcad34c4?w=900","11:00","23:00",4.7},
 {2,"Royal Dine","Guntur","Multi-cuisine","A relaxed premium dining experience for celebrations and dinners.","₹₹₹","https://images.unsplash.com/photo-1514933651103-005eec06c04b?w=900","12:00","23:00",4.8},
 {3,"Food Court","Perecherla","Fast Food","Quick bites, burgers, pizzas and snacks in a casual setting.","₹","https://images.unsplash.com/photo-1555396273-367ea4eb4db5?w=900","10:00","22:00",4.4},
 {4,"Green Bowl","Guntur","Vegetarian","Fresh vegetarian meals, wholesome bowls and South Indian favourites.","₹₹","https://images.unsplash.com/photo-1512621776951-a57141f2e278?w=900","09:00","21:00",4.5}
};
Table tables[] = {
 {1,1,2,"Table 1"},{2,1,2,"Table 2"},{3,1,4,"Table 3"},{4,1,4,"Table 4"},{5,1,6,"Table 5"},
 {6,2,2,"Table 1"},{7,2,4,"Table 2"},{8,2,4,"Table 3"},{9,2,6,"Table 4"},
 {10,3,2,"Table 1"},{11,3,4,"Table 2"},{12,3,4,"Table 3"},
 {13,4,2,"Table 1"},{14,4,4,"Table 2"},{15,4,6,"Table 3"}
};
Booking bookings[MAX_BOOKINGS];
int booking_count=0, next_id=1001;
const int restaurant_count=4, table_count=15;

static void response(int fd,int code,const char *type,const char *body) {
 char head[512]; const char *msg=code==200?"OK":code==201?"Created":code==400?"Bad Request":code==404?"Not Found":code==409?"Conflict":"Server Error";
 snprintf(head,sizeof(head),"HTTP/1.1 %d %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type\r\nConnection: close\r\n\r\n",code,msg,type,strlen(body));
 send(fd,head,strlen(head),0); send(fd,body,strlen(body),0);
}
static void getstr(const char *src,const char *key,char *out,size_t cap) {
 char pat[80]; snprintf(pat,sizeof(pat),"\"%s\"",key); const char *p=strstr(src,pat);
 if(!p){out[0]=0;return;} p=strchr(p,':'); if(!p){out[0]=0;return;} p++; while(*p==' '||*p=='\t')p++;
 if(*p=='"'){p++;size_t i=0;while(*p&&*p!='"'&&i+1<cap){if(*p=='\\'&&p[1])p++;out[i++]=*p++;}out[i]=0;}
 else {size_t i=0;while(*p&&*p!=','&&*p!='}'&&i+1<cap)out[i++]=*p++;out[i]=0;}
}
static int getint(const char *src,const char *key,int def){char x[32];getstr(src,key,x,sizeof(x));return x[0]?atoi(x):def;}
static int overlap(const char *a,const char *b,const char *c,const char *d){return strcmp(a,d)<0 && strcmp(c,b)<0;}
static int free_table(int tid,const char *date,const char *start,const char *end){
 for(int i=0;i<booking_count;i++) if(bookings[i].table_id==tid && !strcmp(bookings[i].date,date) && !strcmp(bookings[i].status,"CONFIRMED") && overlap(start,end,bookings[i].start,bookings[i].end)) return 0;
 return 1;
}
static void api_restaurants(int fd,const char *url){
 char search[100]=""; const char *p=strstr(url,"search="); if(p){p+=7;snprintf(search,sizeof(search),"%s",p);char *amp=strchr(search,'&');if(amp)*amp=0;}
 char out[20000];size_t n=0;n+=sprintf(out+n,"[");int first=1;
 for(int i=0;i<restaurant_count;i++){Restaurant *r=&restaurants[i];char hay[180];snprintf(hay,sizeof(hay),"%s %s %s",r->name,r->location,r->cuisine);
 if(search[0]&&!strcasestr(hay,search))continue;
 n+=snprintf(out+n,sizeof(out)-n,"%s{\"id\":%d,\"name\":\"%s\",\"location\":\"%s\",\"cuisine\":\"%s\",\"description\":\"%s\",\"price\":\"%s\",\"rating\":%.1f,\"image\":\"%s\",\"opening\":\"%s\",\"closing\":\"%s\"}",first?"":",",r->id,r->name,r->location,r->cuisine,r->description,r->price,r->rating,r->image,r->opening,r->closing);first=0;
 }snprintf(out+n,sizeof(out)-n,"]");response(fd,200,"application/json",out);
}
static void api_slots(int fd,const char *url){
 int rid=0,guests=2;char date[16]="";const char *p=strstr(url,"restaurant_id=");if(p)rid=atoi(p+14);p=strstr(url,"date=");if(p)sscanf(p+5,"%15[^&]",date);p=strstr(url,"guests=");if(p)guests=atoi(p+7);
 const char *times[]={"11:00","12:00","13:00","14:00","17:00","18:00","19:00","20:00","21:00"};char out[4096];size_t n=0;n+=sprintf(out+n,"[");
 for(int i=0;i<9;i++){int hour=atoi(times[i]);char end[8];snprintf(end,sizeof(end),"%02d:00",hour+2);int available=0;
 for(int t=0;t<table_count;t++)if(tables[t].restaurant_id==rid&&tables[t].seats>=guests&&free_table(tables[t].id,date,times[i],end)){available=1;break;}
 n+=snprintf(out+n,sizeof(out)-n,"%s{\"time\":\"%s\",\"available\":%s}",i?",":"",times[i],available?"true":"false");
 }snprintf(out+n,sizeof(out)-n,"]");response(fd,200,"application/json",out);
}
static void add_booking(int fd,const char *body){
 char name[60],phone[24],date[16],tm[8];getstr(body,"customer_name",name,sizeof(name));getstr(body,"phone",phone,sizeof(phone));getstr(body,"date",date,sizeof(date));getstr(body,"time",tm,sizeof(tm));
 int rid=getint(body,"restaurant_id",0),guests=getint(body,"guests",2);
 if(!name[0]||!phone[0]||!date[0]||!tm[0]||rid<1||rid>restaurant_count||guests<1||guests>12){response(fd,400,"application/json","{\"error\":\"Enter valid booking details.\"}");return;}
 if(booking_count>=MAX_BOOKINGS){response(fd,500,"application/json","{\"error\":\"Booking capacity reached. Please try later.\"}");return;}
 int hour=atoi(tm);char end[8];snprintf(end,sizeof(end),"%02d:00",hour+2);int chosen=-1;
 for(int t=0;t<table_count;t++)if(tables[t].restaurant_id==rid&&tables[t].seats>=guests&&free_table(tables[t].id,date,tm,end)){chosen=t;break;}
 if(chosen<0){response(fd,409,"application/json","{\"error\":\"No suitable table is available for this slot. Please choose another time.\"}");return;}
 Booking *b=&bookings[booking_count++];b->id=next_id++;b->restaurant_id=rid;b->table_id=tables[chosen].id;b->guests=guests;
 snprintf(b->customer,sizeof(b->customer),"%s",name);snprintf(b->phone,sizeof(b->phone),"%s",phone);snprintf(b->date,sizeof(b->date),"%s",date);snprintf(b->start,sizeof(b->start),"%s",tm);snprintf(b->end,sizeof(b->end),"%s",end);strcpy(b->status,"CONFIRMED");
 char out[256];snprintf(out,sizeof(out),"{\"success\":true,\"booking_id\":%d,\"table\":\"%s\",\"message\":\"Your table is confirmed!\"}",b->id,tables[chosen].name);response(fd,201,"application/json",out);
}
static void api_bookings(int fd,const char *url){
 char phone[24]="";const char *p=strstr(url,"phone=");if(p)sscanf(p+6,"%23[^&]",phone);char out[20000];size_t n=0;n+=sprintf(out+n,"[");int first=1;
 for(int i=booking_count-1;i>=0;i--){Booking *b=&bookings[i];if(phone[0]&&strcmp(phone,b->phone))continue;Restaurant *r=&restaurants[b->restaurant_id-1];Table *t=&tables[b->table_id-1];
 n+=snprintf(out+n,sizeof(out)-n,"%s{\"id\":%d,\"restaurant\":\"%s\",\"date\":\"%s\",\"time\":\"%s\",\"end_time\":\"%s\",\"guests\":%d,\"status\":\"%s\",\"table\":\"%s\",\"customer\":\"%s\",\"phone\":\"%s\"}",first?"":",",b->id,r->name,b->date,b->start,b->end,b->guests,b->status,t->name,b->customer,b->phone);first=0;
 }snprintf(out+n,sizeof(out)-n,"]");response(fd,200,"application/json",out);
}
static void cancel(int fd,const char *url){
 int id=0;char phone[24]="";const char *p=strstr(url,"id=");if(p)id=atoi(p+3);p=strstr(url,"phone=");if(p)sscanf(p+6,"%23[^&]",phone);
 for(int i=0;i<booking_count;i++)if(bookings[i].id==id&&!strcmp(bookings[i].phone,phone)&&!strcmp(bookings[i].status,"CONFIRMED")){strcpy(bookings[i].status,"CANCELLED");response(fd,200,"application/json","{\"success\":true,\"message\":\"Booking cancelled.\"}");return;}
 response(fd,404,"application/json","{\"error\":\"Booking not found.\"}");
}
static void static_file(int fd,const char *path){
 if(strstr(path,"..")){response(fd,404,"text/plain","Not found");return;}char name[300];snprintf(name,sizeof(name),"public%s",!strcmp(path,"/")?"/index.html":path);
 FILE *f=fopen(name,"rb");if(!f){response(fd,404,"text/plain","Not found");return;}const char *type=strstr(path,".css")?"text/css":strstr(path,".js")?"application/javascript":"text/html";fseek(f,0,SEEK_END);long len=ftell(f);rewind(f);
 char h[256];snprintf(h,sizeof(h),"HTTP/1.1 200 OK\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %ld\r\nConnection: close\r\n\r\n",type,len);send(fd,h,strlen(h),0);char buf[8192];size_t n;while((n=fread(buf,1,sizeof(buf),f))>0)send(fd,buf,n,0);fclose(f);
}
static void handle(int fd){
 char req[BUF];int len=(int)recv(fd,req,sizeof(req)-1,0);if(len<=0)return;req[len]=0;char method[12],url[1024];sscanf(req,"%11s %1023s",method,url);char *body=strstr(req,"\r\n\r\n");body=body?body+4:"";
 if(!strcmp(method,"OPTIONS")){response(fd,200,"application/json","{}");return;}
 if(!strcmp(method,"GET")&&!strncmp(url,"/api/restaurants",16))api_restaurants(fd,url);
 else if(!strcmp(method,"GET")&&!strncmp(url,"/api/slots?",11))api_slots(fd,url);
 else if(!strcmp(method,"GET")&&!strncmp(url,"/api/bookings",13))api_bookings(fd,url);
 else if(!strcmp(method,"POST")&&!strcmp(url,"/api/bookings"))add_booking(fd,body);
 else if(!strcmp(method,"DELETE")&&!strncmp(url,"/api/bookings?",14))cancel(fd,url);
 else if(!strncmp(url,"/api/",5))response(fd,404,"application/json","{\"error\":\"API endpoint not found.\"}");
 else if(!strcmp(method,"GET"))static_file(fd,url);else response(fd,400,"text/plain","Bad request");
}
int main(void){
 int server=socket(AF_INET,SOCK_STREAM,0);if(server<0){perror("socket");return 1;}int opt=1;setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&opt,sizeof(opt));
 struct sockaddr_in addr={0};addr.sin_family=AF_INET;addr.sin_addr.s_addr=INADDR_ANY;addr.sin_port=htons((unsigned short)(getenv("PORT")?atoi(getenv("PORT")):8080));
 if(bind(server,(struct sockaddr*)&addr,sizeof(addr))<0||listen(server,32)<0){perror("bind/listen");return 1;}printf("Smart Dine running on port %d\n",ntohs(addr.sin_port));
 while(1){int client=accept(server,NULL,NULL);if(client>=0){handle(client);close(client);}}close(server);return 0;
}
