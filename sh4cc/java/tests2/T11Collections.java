import java.util.*;
public class T11Collections {
    public static void main(String[] args) {
        HashMap<String, Integer> hm = new HashMap<String, Integer>();
        String[] words = { "banana", "apple", "cherry", "date", "elderberry", "fig", "grape", "honeydew", "kiwi", "lemon", "mango", "nectarine", "orange", "papaya", "quince" };
        for (int i = 0; i < words.length; i++) hm.put(words[i], i);
        System.out.println(hm);
        System.out.println(hm.keySet());
        System.out.println(hm.values());
        hm.remove("fig"); hm.put("zucchini", 99);
        for (Map.Entry<String, Integer> e : hm.entrySet()) System.out.print(e.getKey() + ":" + e.getValue() + " ");
        System.out.println();
        HashSet<Integer> hs = new HashSet<Integer>();
        for (int i = 0; i < 40; i += 3) hs.add(i * 7 % 50);
        System.out.println(hs);
        LinkedHashMap<String, Integer> lru = new LinkedHashMap<String, Integer>(16, 0.75f, true) {
            protected boolean removeEldestEntry(Map.Entry<String, Integer> e) { return size() > 3; }
        };
        lru.put("a", 1); lru.put("b", 2); lru.put("c", 3); lru.get("a"); lru.put("d", 4);
        System.out.println(lru);
        TreeMap<String, Integer> tm = new TreeMap<String, Integer>(hm);
        System.out.println(tm + " " + tm.firstKey() + " " + tm.lastKey() + " " + tm.floorKey("c") + " " + tm.ceilingKey("c") + " " + tm.headMap("c") + " " + tm.tailMap("o"));
        TreeSet<Integer> ts = new TreeSet<Integer>(Arrays.asList(5, 3, 9, 1, 7, 3));
        System.out.println(ts + " " + ts.first() + " " + ts.last() + " " + ts.higher(5) + " " + ts.lower(5) + " " + ts.descendingIterator().next());
        PriorityQueue<Integer> pq = new PriorityQueue<Integer>();
        int[] vs = { 8, 3, 5, 1, 9, 2, 7 };
        for (int v : vs) pq.add(v);
        System.out.println(pq);
        StringBuffer sb = new StringBuffer();
        while (!pq.isEmpty()) sb.append(pq.poll()).append(' ');
        System.out.println(sb);
        PriorityQueue<String> pq2 = new PriorityQueue<String>(11, Collections.reverseOrder());
        for (String w : words) pq2.offer(w);
        System.out.println(pq2.poll() + " " + pq2.poll() + " " + pq2.size());
        ArrayDeque<Integer> dq = new ArrayDeque<Integer>();
        for (int i = 0; i < 20; i++) { if (i % 2 == 0) dq.addFirst(i); else dq.addLast(i); }
        System.out.println(dq + " " + dq.pollFirst() + " " + dq.pollLast() + " " + dq.peekFirst() + " " + dq.size());
        LinkedList<String> ll = new LinkedList<String>();
        ll.add("x"); ll.addFirst("w"); ll.addLast("y"); ll.add(1, "q");
        System.out.println(ll + " " + ll.getFirst() + " " + ll.getLast() + " " + ll.indexOf("y") + " " + ll.removeFirst() + " " + ll);
        Iterator<String> it = ll.iterator(); while (it.hasNext()) if (it.next().equals("x")) it.remove();
        System.out.println(ll);
        ArrayList<Integer> al = new ArrayList<Integer>();
        for (int i = 0; i < 10; i++) al.add(i * i);
        List<Integer> sub = al.subList(2, 6);
        System.out.println(sub + " " + sub.size() + " " + sub.indexOf(16));
        sub.set(0, -1); sub.remove(1);
        System.out.println(al);
        Integer[] arr = al.toArray(new Integer[0]);
        System.out.println(arr.length + " " + arr[0] + " " + Arrays.toString(arr));
        String[] sa = new String[] { "b", "a" }; String[] sb2 = new ArrayList<String>(Arrays.asList(sa)).toArray(new String[5]);
        System.out.println(sb2.length + " " + sb2[0] + " " + sb2[2]);
        ListIterator<Integer> li = al.listIterator(al.size());
        StringBuffer r = new StringBuffer(); while (li.hasPrevious()) r.append(li.previous()).append(','); System.out.println(r);
        Hashtable<String, Integer> ht = new Hashtable<String, Integer>();
        for (int i = 0; i < 12; i++) ht.put(words[i], i);
        System.out.println(ht);
        Properties p = new Properties(); p.setProperty("b", "2"); p.setProperty("a", "1"); p.setProperty("c", "3");
        System.out.println(new TreeMap<Object, Object>(p) + " " + p.getProperty("a") + " " + p.getProperty("z", "dflt"));
        BitSet bs = new BitSet(); bs.set(1); bs.set(5); bs.set(64); System.out.println(bs + " " + bs.cardinality() + " " + bs.length() + " " + bs.nextSetBit(2));
        List<Integer> nums = new ArrayList<Integer>(Arrays.asList(5, 2, 8, 1, 9, 3));
        Collections.sort(nums); System.out.println(nums + " " + Collections.max(nums) + " " + Collections.min(nums) + " " + Collections.binarySearch(nums, 8));
        Collections.reverse(nums); System.out.println(nums);
        Collections.shuffle(nums, new Random(42)); System.out.println(nums);
        System.out.println(Collections.frequency(Arrays.asList(1, 2, 1, 3, 1), 1) + " " + Collections.nCopies(3, "ab") + " " + Collections.emptyList());
        Stack<Integer> st = new Stack<Integer>(); st.push(1); st.push(2); st.push(3); System.out.println(st + " " + st.pop() + " " + st.peek() + " " + st.search(1));
        Vector<String> v = new Vector<String>(); v.addElement("p"); v.addElement("q"); Enumeration<String> en = v.elements(); while (en.hasMoreElements()) System.out.print(en.nextElement()); System.out.println();
        HashMap<Integer, String> big = new HashMap<Integer, String>(); for (int i = 0; i < 100; i += 7) big.put(i * 31, "v" + i); System.out.println(big);
        Set<String> ks = new TreeSet<String>(hm.keySet()); System.out.println(ks.equals(hm.keySet()) + " " + hm.equals(new HashMap<String, Integer>(hm)) + " " + hm.hashCode());
        Random rnd = new Random(7); System.out.println(rnd.nextInt(100) + " " + rnd.nextInt() + " " + rnd.nextDouble() + " " + rnd.nextLong() + " " + rnd.nextBoolean() + " " + rnd.nextGaussian());
        System.out.println(new Date(86400000L * 365 * 30 + 12345678L));
    }
}
