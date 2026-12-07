/* JNIDEMO.C: a native library for JniDemo.java.
 *   cc -d jnidemo        builds JNIDEMO.DLL      (the table at the end is the library's entry point)
 *   cc -r JniDemo.java   runs the Java side: System.loadLibrary("jnidemo") finds JNIDEMO.DLL in this folder */
#include <jni.h>

JNIEXPORT jint JNICALL Java_JniDemo_add(JNIEnv *env, jclass cls, jint a, jint b)
{
    return a + b;
}

/* sum of an int[] (the elements are handed out in place) */
JNIEXPORT jint JNICALL Java_JniDemo_sum(JNIEnv *env, jclass cls, jarray arr)
{
    jint n = (*env)->GetArrayLength(env, arr);
    jint *p = (*env)->GetIntArrayElements(env, arr, 0);
    jint i, s = 0;
    for (i = 0; i < n; i++)
        s += p[i];
    (*env)->ReleaseIntArrayElements(env, arr, p, 0);
    return s;
}

/* reverses a String */
JNIEXPORT jstring JNICALL Java_JniDemo_reverse(JNIEnv *env, jclass cls, jstring s)
{
    const char *u = (*env)->GetStringUTFChars(env, s, 0);
    char buf[100];
    int n = 0, i;
    while (u[n] && n < 99)
        n++;
    for (i = 0; i < n; i++)
        buf[i] = u[n - 1 - i];
    buf[n] = 0;
    (*env)->ReleaseStringUTFChars(env, s, u);
    return (*env)->NewStringUTF(env, buf);
}

/* fills an array and calls back into Java: static void report(int) */
JNIEXPORT void JNICALL Java_JniDemo_squares(JNIEnv *env, jclass cls, jarray out)
{
    jint n = (*env)->GetArrayLength(env, out);
    jint i;
    jmethodID report = (*env)->GetStaticMethodID(env, cls, "report", "(I)V");
    for (i = 0; i < n; i++) {
        jvalue v;
        jint sq = i * i;
        (*env)->SetIntArrayRegion(env, out, i, 1, &sq);
        v.value = sq;
        (*env)->CallStaticVoidMethodA(env, cls, report, &v);
    }
}

/* throws */
JNIEXPORT void JNICALL Java_JniDemo_fail(JNIEnv *env, jclass cls, jstring why)
{
    const char *u = (*env)->GetStringUTFChars(env, why, 0);
    jclass ex = (*env)->FindClass(env, "java/lang/IllegalStateException");
    (*env)->ThrowNew(env, ex, u);
    (*env)->ReleaseStringUTFChars(env, why, u);
}

/* an instance method reading a field of its object */
JNIEXPORT jint JNICALL Java_JniDemo_twice(JNIEnv *env, jobject self)
{
    jclass c = (*env)->GetObjectClass(env, self);
    jfieldID f = (*env)->GetFieldID(env, c, "value", "I");
    return 2 * (*env)->GetIntField(env, self, f);
}

JNI_TABLE_BEGIN
    JNI_NATIVE(Java_JniDemo_add)
    JNI_NATIVE(Java_JniDemo_sum)
    JNI_NATIVE(Java_JniDemo_reverse)
    JNI_NATIVE(Java_JniDemo_squares)
    JNI_NATIVE(Java_JniDemo_fail)
    JNI_NATIVE(Java_JniDemo_twice)
JNI_TABLE_END

int main(void)
{
    return 0;
}
