/* jni.h: the Java Native Interface as Neptune's JVM (java/vm/jni.c) offers it.  Compiles with sh4cc (no unions).
 *
 * A native library has no import table: it is a normal program image whose entry point is the table of its natives.
 *
 *     JNIEXPORT jint JNICALL Java_Demo_add(JNIEnv *env, jclass cls, jint a, jint b) { return a + b; }
 *     JNI_TABLE_BEGIN
 *         JNI_NATIVE(Java_Demo_add)
 *     JNI_TABLE_END
 *     int main(void) { return 0; }
 *
 * build:  cc -r jnidemo   (shlink -e _jni_natives)      load:  System.loadLibrary("jnidemo");
 *
 * Supported: int, boolean, byte, char, short, float and reference arguments and results (not long or double); strings
 * (UTF-8), primitive and object arrays (elements are handed out in place), fields, Call<T>MethodA (the A forms
 * only: arguments in a jvalue array, two ints per element, the value first), exceptions (ThrowNew, ExceptionCheck).
 * The slot numbers are the real JNI ones; slots that are not named here are empty. */
#ifndef NEPTUNE_JNI_H
#define NEPTUNE_JNI_H
#define JNIEXPORT
#define JNICALL
#define JNI_FALSE 0
#define JNI_TRUE 1
#define JNI_OK 0
#define JNI_COMMIT 1
#define JNI_ABORT 2
typedef int jint;
typedef int jboolean;
typedef signed char jbyte;
typedef unsigned short jchar;
typedef short jshort;
typedef float jfloat;
typedef int jsize;
typedef int jobject;
typedef int jclass;
typedef int jstring;
typedef int jarray;
typedef int jobjectArray;
typedef int jthrowable;
typedef int jmethodID;
typedef int jfieldID;
typedef struct { int value; int unused; } jvalue;
typedef struct JNINativeInterface_ JNINativeInterface;
typedef const JNINativeInterface *JNIEnv;
struct JNINativeInterface_ {
    void *reserved0;
    void *reserved1;
    void *reserved2;
    void *reserved3;
    jint (*GetVersion)(JNIEnv *env);
    void *reserved5;
    jclass (*FindClass)(JNIEnv *env,const char *name);
    void *reserved7;
    void *reserved8;
    void *reserved9;
    void *reserved10;
    void *reserved11;
    void *reserved12;
    void *reserved13;
    jint (*ThrowNew)(JNIEnv *env,jclass cls,const char *msg);
    jobject (*ExceptionOccurred)(JNIEnv *env);
    void *reserved16;
    void (*ExceptionClear)(JNIEnv *env);
    void *reserved18;
    void *reserved19;
    void *reserved20;
    jobject (*NewGlobalRef)(JNIEnv *env,jobject o);
    void (*DeleteGlobalRef)(JNIEnv *env,jobject o);
    void (*DeleteLocalRef)(JNIEnv *env,jobject o);
    jboolean (*IsSameObject)(JNIEnv *env,jobject a,jobject b);
    jobject (*NewLocalRef)(JNIEnv *env,jobject o);
    void *reserved26;
    void *reserved27;
    void *reserved28;
    void *reserved29;
    void *reserved30;
    jclass (*GetObjectClass)(JNIEnv *env,jobject o);
    jboolean (*IsInstanceOf)(JNIEnv *env,jobject o,jclass c);
    jmethodID (*GetMethodID)(JNIEnv *env,jclass c,const char *name,const char *sig);
    void *reserved34;
    void *reserved35;
    jobject (*CallObjectMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved37;
    void *reserved38;
    jboolean (*CallBooleanMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved40;
    void *reserved41;
    jbyte (*CallByteMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved43;
    void *reserved44;
    jchar (*CallCharMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved46;
    void *reserved47;
    jshort (*CallShortMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved49;
    void *reserved50;
    jint (*CallIntMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved52;
    void *reserved53;
    void *reserved54;
    void *reserved55;
    void *reserved56;
    jfloat (*CallFloatMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved58;
    void *reserved59;
    void *reserved60;
    void *reserved61;
    void *reserved62;
    void (*CallVoidMethodA)(JNIEnv *env,jobject o,jmethodID m,const jvalue *args);
    void *reserved64;
    void *reserved65;
    void *reserved66;
    void *reserved67;
    void *reserved68;
    void *reserved69;
    void *reserved70;
    void *reserved71;
    void *reserved72;
    void *reserved73;
    void *reserved74;
    void *reserved75;
    void *reserved76;
    void *reserved77;
    void *reserved78;
    void *reserved79;
    void *reserved80;
    void *reserved81;
    void *reserved82;
    void *reserved83;
    void *reserved84;
    void *reserved85;
    void *reserved86;
    void *reserved87;
    void *reserved88;
    void *reserved89;
    void *reserved90;
    void *reserved91;
    void *reserved92;
    void *reserved93;
    jfieldID (*GetFieldID)(JNIEnv *env,jclass c,const char *name,const char *sig);
    jobject (*GetObjectField)(JNIEnv *env,jobject o,jfieldID f);
    jboolean (*GetBooleanField)(JNIEnv *env,jobject o,jfieldID f);
    jbyte (*GetByteField)(JNIEnv *env,jobject o,jfieldID f);
    jchar (*GetCharField)(JNIEnv *env,jobject o,jfieldID f);
    jshort (*GetShortField)(JNIEnv *env,jobject o,jfieldID f);
    jint (*GetIntField)(JNIEnv *env,jobject o,jfieldID f);
    void *reserved101;
    jfloat (*GetFloatField)(JNIEnv *env,jobject o,jfieldID f);
    void *reserved103;
    void (*SetObjectField)(JNIEnv *env,jobject o,jfieldID f,jobject v);
    void (*SetBooleanField)(JNIEnv *env,jobject o,jfieldID f,jboolean v);
    void (*SetByteField)(JNIEnv *env,jobject o,jfieldID f,jbyte v);
    void (*SetCharField)(JNIEnv *env,jobject o,jfieldID f,jchar v);
    void (*SetShortField)(JNIEnv *env,jobject o,jfieldID f,jshort v);
    void (*SetIntField)(JNIEnv *env,jobject o,jfieldID f,jint v);
    void *reserved110;
    void (*SetFloatField)(JNIEnv *env,jobject o,jfieldID f,jfloat v);
    void *reserved112;
    jmethodID (*GetStaticMethodID)(JNIEnv *env,jclass c,const char *name,const char *sig);
    void *reserved114;
    void *reserved115;
    jobject (*CallStaticObjectMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved117;
    void *reserved118;
    jboolean (*CallStaticBooleanMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved120;
    void *reserved121;
    jbyte (*CallStaticByteMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved123;
    void *reserved124;
    jchar (*CallStaticCharMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved126;
    void *reserved127;
    jshort (*CallStaticShortMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved129;
    void *reserved130;
    jint (*CallStaticIntMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved132;
    void *reserved133;
    void *reserved134;
    void *reserved135;
    void *reserved136;
    jfloat (*CallStaticFloatMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    void *reserved138;
    void *reserved139;
    void *reserved140;
    void *reserved141;
    void *reserved142;
    void (*CallStaticVoidMethodA)(JNIEnv *env,jclass c,jmethodID m,const jvalue *args);
    jfieldID (*GetStaticFieldID)(JNIEnv *env,jclass c,const char *name,const char *sig);
    jobject (*GetStaticObjectField)(JNIEnv *env,jclass c,jfieldID f);
    jboolean (*GetStaticBooleanField)(JNIEnv *env,jclass c,jfieldID f);
    jbyte (*GetStaticByteField)(JNIEnv *env,jclass c,jfieldID f);
    jchar (*GetStaticCharField)(JNIEnv *env,jclass c,jfieldID f);
    jshort (*GetStaticShortField)(JNIEnv *env,jclass c,jfieldID f);
    jint (*GetStaticIntField)(JNIEnv *env,jclass c,jfieldID f);
    void *reserved151;
    jfloat (*GetStaticFloatField)(JNIEnv *env,jclass c,jfieldID f);
    void *reserved153;
    void (*SetStaticObjectField)(JNIEnv *env,jclass c,jfieldID f,jobject v);
    void (*SetStaticBooleanField)(JNIEnv *env,jclass c,jfieldID f,jboolean v);
    void (*SetStaticByteField)(JNIEnv *env,jclass c,jfieldID f,jbyte v);
    void (*SetStaticCharField)(JNIEnv *env,jclass c,jfieldID f,jchar v);
    void (*SetStaticShortField)(JNIEnv *env,jclass c,jfieldID f,jshort v);
    void (*SetStaticIntField)(JNIEnv *env,jclass c,jfieldID f,jint v);
    void *reserved160;
    void (*SetStaticFloatField)(JNIEnv *env,jclass c,jfieldID f,jfloat v);
    void *reserved162;
    void *reserved163;
    jint (*GetStringLength)(JNIEnv *env,jstring s);
    void *reserved165;
    void *reserved166;
    jstring (*NewStringUTF)(JNIEnv *env,const char *s);
    jint (*GetStringUTFLength)(JNIEnv *env,jstring s);
    const char * (*GetStringUTFChars)(JNIEnv *env,jstring s,jboolean *copy);
    void (*ReleaseStringUTFChars)(JNIEnv *env,jstring s,const char *p);
    jint (*GetArrayLength)(JNIEnv *env,jarray a);
    jobjectArray (*NewObjectArray)(JNIEnv *env,jint n,jclass c,jobject init);
    jobject (*GetObjectArrayElement)(JNIEnv *env,jobjectArray a,jint i);
    void (*SetObjectArrayElement)(JNIEnv *env,jobjectArray a,jint i,jobject v);
    jarray (*NewBooleanArray)(JNIEnv *env,jint n);
    jarray (*NewByteArray)(JNIEnv *env,jint n);
    jarray (*NewCharArray)(JNIEnv *env,jint n);
    jarray (*NewShortArray)(JNIEnv *env,jint n);
    jarray (*NewIntArray)(JNIEnv *env,jint n);
    void *reserved180;
    jarray (*NewFloatArray)(JNIEnv *env,jint n);
    void *reserved182;
    jboolean * (*GetBooleanArrayElements)(JNIEnv *env,jarray a,jboolean *copy);
    jbyte * (*GetByteArrayElements)(JNIEnv *env,jarray a,jboolean *copy);
    jchar * (*GetCharArrayElements)(JNIEnv *env,jarray a,jboolean *copy);
    jshort * (*GetShortArrayElements)(JNIEnv *env,jarray a,jboolean *copy);
    jint * (*GetIntArrayElements)(JNIEnv *env,jarray a,jboolean *copy);
    void *reserved188;
    jfloat * (*GetFloatArrayElements)(JNIEnv *env,jarray a,jboolean *copy);
    void *reserved190;
    void (*ReleaseBooleanArrayElements)(JNIEnv *env,jarray a,jboolean *p,jint mode);
    void (*ReleaseByteArrayElements)(JNIEnv *env,jarray a,jbyte *p,jint mode);
    void (*ReleaseCharArrayElements)(JNIEnv *env,jarray a,jchar *p,jint mode);
    void (*ReleaseShortArrayElements)(JNIEnv *env,jarray a,jshort *p,jint mode);
    void (*ReleaseIntArrayElements)(JNIEnv *env,jarray a,jint *p,jint mode);
    void *reserved196;
    void (*ReleaseFloatArrayElements)(JNIEnv *env,jarray a,jfloat *p,jint mode);
    void *reserved198;
    void (*GetBooleanArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,jboolean *buf);
    void (*GetByteArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,jbyte *buf);
    void (*GetCharArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,jchar *buf);
    void (*GetShortArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,jshort *buf);
    void (*GetIntArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,jint *buf);
    void *reserved204;
    void (*GetFloatArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,jfloat *buf);
    void *reserved206;
    void (*SetBooleanArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,const jboolean *buf);
    void (*SetByteArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,const jbyte *buf);
    void (*SetCharArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,const jchar *buf);
    void (*SetShortArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,const jshort *buf);
    void (*SetIntArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,const jint *buf);
    void *reserved212;
    void (*SetFloatArrayRegion)(JNIEnv *env,jarray a,jint start,jint len,const jfloat *buf);
    void *reserved214;
    void *reserved215;
    void *reserved216;
    void *reserved217;
    void *reserved218;
    void *reserved219;
    void *reserved220;
    void *reserved221;
    void *reserved222;
    void *reserved223;
    void *reserved224;
    void *reserved225;
    void *reserved226;
    void *reserved227;
    jboolean (*ExceptionCheck)(JNIEnv *env);
    void *reserved229;
    void *reserved230;
    void *reserved231;
    void *reserved232;
    void *reserved233;
    void *reserved234;
    void *reserved235;
    void *reserved236;
    void *reserved237;
    void *reserved238;
    void *reserved239;
};
/* the table of natives, found through the image's entry point */
typedef struct { const char *name; void *function; } JNINative;
#define JNI_TABLE_BEGIN const JNINative jni_natives[] = {
#define JNI_NATIVE(fn) { #fn, (void *)fn },
#define JNI_TABLE_END { 0, 0 } };
#endif
