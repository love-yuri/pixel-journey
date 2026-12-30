<script setup lang="ts">
import { ref } from 'yuri-ui'

const status = ref('复制')
function copy(): void { status.value = '已复制' }
function select(index: number): void { status.value = '第 ' + index + ' 项' }
</script>

<template>
  <VBox>
    <Button @click="copy">{{ status }}</Button>
    <button @click="copy">复制</button>
    <Button @click="select(1)">选中</Button>

    <!-- @vue-expect-error 回调名拼错 -->
    <Button @click="copi" />
    <!-- @vue-expect-error click 不提供参数 -->
    <Button @click="select" />
    <!-- @vue-expect-error 小写 button 同样使用原生控件的事件签名 -->
    <button @click="select" />
    <!-- @vue-expect-error 未声明的事件 -->
    <Button @clack="copy" />
  </VBox>
</template>
